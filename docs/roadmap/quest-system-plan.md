# Quest system plan (ASGE)

## Implementation status
The sections after this one are the original design. Where they disagree with this section, this section describes the code (`src/ASGE/Game/Design/Quests`).

| Phase | State |
|---|---|
| 0: event bus | Done |
| 1: registry, definitions, loader | Done |
| 2: `QuestManager` state machine | Done, without the reentrancy queue |
| 3: save / load | Done |
| 4: vocabulary | Done except `Reward` |
| 5: quest editor | Steps 1 to 4 done (window and stage graph); generator and vocabulary export open (see Phase 5) |

### Differences from the design

**Setup and files**
| Design | Implemented |
|---|---|
| `manager.RegisterEvent<T>` and `manager.RegisterFilterType<F>` | `manager.Registry().Register<T>` and `.RegisterFilterType<F>` |
| The game loads one file per quest | The game loads one `<QuestSet>` file, which declares the flags and lists each quest file with its name |
| Fields given as `{ "target", &T::mTarget }` | `reflect::FieldInfo::Make<&T::mTarget>("target")` |

**Matching**
| Design | Implemented |
|---|---|
| A converter turns filter text into the field's type once, at load | A filter type has a match function, run on every event with the filter text, and an optional validator, run at load |
| `ObjectiveDef` holds the registry entry and converted values | It holds the event name and filter strings |
| Name-to-id types need a converter each | `NameTable<Id>` with `RegisterNameFilter` covers them |
| A range / comparison predicate hook | Not for objectives. Conditions cover checks on quest start and branching |

**Conditions**
| Design | Implemented |
|---|---|
| `<MinLevel value="5"/>` | `<Condition name="MinLevel" value="5"/>`, registered with `RegisterCondition` |
| `<Transition if="flag:spared_pup" goto="x"/>` | `<Transition goto="x">` with condition elements as children |
| `AnyOf` "could be added later" | `AnyOf`, `AllOf`, `Not`, `QuestCompleted`, `QuestStatus` and `Flag` work in prerequisites and transitions |
| The manager re-checks locked quests when a quest completes | Prerequisites are checked on demand by `Start` and `CanStart`. A quest that does not meet them stays `Available` |
| `Locked` not described | A quest is `Locked` only when another quest's `<Excludes>` locked it. `Excludes` is one-way |

**Running**
| Design | Implemented |
|---|---|
| Events from handlers go into a queue | No queue. `OnEnter` and lifecycle hooks run after every quest has seen the event, so a nested event cannot move a quest that has not handled the current one |
| Actions are `SetFlag` | `SetFlag` and `<Action name>`, registered with `RegisterAction` |
| Lifecycle notifications not described | `ConnectOnQuest{Entered, StageEntered, StageCompleted, Completed, Failed}` on the registry |

**Not implemented:** `<Reward>` and the `repeatable` attribute. `<Reward>` fails to load as an unknown element; `repeatable` is ignored. Use `<Action>` in the final stage's `OnEnter` for rewards.

**Answered open questions:** signals support disconnect; type ids come from `Core/Meta/RTTI`; the flag store is new (`FlagStore`); the bus is in `Core/Events` and the quest system in `Game/Design/Quests`; a field type needs only a filter type.

## Possible improvements
In the order worth doing them:

1. **Move the lifecycle signals to `QuestManager`.** The registry never fires them, and they are why the manager is its `friend`.
2. **One "named callbacks" type** for actions and conditions, which are two copies of the same code.
3. **Report registration mistakes.** A repeated action or condition name silently keeps the first. A failed `Register` is easy to ignore.
4. **Validate condition arguments at load**, with an optional validator per condition. A condition that throws while the event bus is emitting ends the program.
5. **Parse several XML elements on one line** (`Core/Formats/XML`). `<Not><Flag name="x"/></Not>` on one line fails to load today.
6. **`<Reward>`**, if `<Action>` turns out to be too limited: it needs attributes passed to the callback.
7. **Flag default values** in `<Flags>`. Loading a save resets every missing flag to `false`, so it must then use the declared default.
8. **Matching performance**, only after profiling (see the section below).

## What a quest is
- A **quest** is one task the player can take on (e.g. "Wolves of the Forest"). It is not a level: a level can contain many quests, and a quest can span levels.
- A quest is made of **stages** (steps, played in order). A stage has **objectives** (things to do). When all non-optional objectives of a stage are done, the quest moves to the next stage. A stage marked final completes the quest.
- One XML file is one quest. The game loads as many files as it has quests. The game decides when a quest starts (entering a level, talking to an NPC, picking up an item); the quest system does not know about levels.
- Several active quests can count the same event independently.

## Who does what

### Classes (things with a job)
| Class | Job | Lives in |
|---|---|---|
| **EventBus** | Delivers typed events from emitters to subscribers. Knows nothing about quests. | engine |
| **QuestEventRegistry** | Lookup table of the events quests can use: event name, its fields' names, how to read each field (getter), how to convert XML text to the field's value (converter), and a matching function. Does not load XML and does not run quests. | engine (owned by `QuestManager`) |
| **QuestLoader** | Reads one quest XML file and builds a `QuestDef`. Uses the registry to validate names and convert filter text into values; reports errors. | engine |
| **QuestManager** | Owns the registry and the running quests. Subscribes to events, matches objectives, counts progress, advances stages. Also does save / load of running quests. | engine |

### Data types (no logic)
- `QuestDef`, `StageDef`, `ObjectiveDef`: the quest as loaded from XML. Never changed at runtime.
- `QuestInstance`: the state of one running quest (state, current stage, one progress counter per objective). Points back at its `QuestDef`.

### Functionality (belongs to a class, not a component)
- **Save / load**: done by `QuestManager`. It writes and restores `QuestInstance`s only; definitions are reloaded from XML. Becomes its own class only if serialization grows.
- **Filter conversion** (XML text to value): done by the registry, using converters registered per field type.
- **Matching**: done by the registry's per-event matching function, called by the manager.

None of these are ECS components. They are engine-level systems and data types outside the ECS.

### Game side
- Event structs, and the code that emits them (combat, inventory, triggers).
- Registrations: `RegisterEvent<T>` per quest-visible event, `RegisterFilterType<F>` per field type.
- The quest XML files, and starting quests.
- Rewards and flags that touch game state.

## How it fits together
1. **Startup (game):** register converters and quest-visible events with the manager.
2. **Load:** `QuestLoader` reads each XML file. It finds events by name in the registry, converts filter text to values with the converters, and builds a `QuestDef`.
3. **Start (game):** the game starts a quest; the manager creates a `QuestInstance`.
4. **Play:** gameplay code calls `Emit<T>` on the bus. The manager's subscription for `T` fires, the manager checks only the objectives waiting on `T` using the registry's matching function, and progress / stage changes happen in the same call.
5. **Save:** the manager writes the instances.

The quest check runs when an event is emitted, never per frame. State-like conditions ("have 5 herbs", "survive 60 seconds") also use events: the inventory emits when the count changes, a timer emits when it elapses.

## Decisions
- Quests are data-driven: XML definitions, loaded into `QuestDef` structs.
- **The event bus is typed and generic via templates.** The engine knows no game events. A game event is a plain C++ struct defined by the game, with real field types (e.g. `struct EnemyKilled { EntityTypeId mTarget; EntityId mKiller; };`). No hashes or string ids in gameplay code.
- Bus API: `Emit<T>( T const& )` and `Subscribe<T>( handler )`. One `Signal<T const&>` per event type, stored by type. The C++ type is the key; the bus derives an internal index from it (`TypeIndex<T>()`, a counter assigned on first use per `T`, or `std::type_index`). Game code never defines event ids.
- **Registering quest-visible events.** The XML refers to events by name (`type="EnemyKilled" target="wolf"`), and C++ cannot read a field by name, so the game registers each quest-visible event once:
  ```
  manager.RegisterEvent<EnemyKilled>( "EnemyKilled", {
      { "target", &EnemyKilled::mTarget },
      { "killer", &EnemyKilled::mKiller },
  } );
  ```
  `RegisterEvent<T>` adds a registry entry and subscribes the manager to `T` on the bus. Events not used by quests need no registration.
- **Registry entry** per event: `name`; `fields[]` of `{ name, getter, converter }`; `matches( event, filters )`. The getter is built from the member pointer. The converter is not passed in the call: it is found by the member's type `F` among the converters registered with `RegisterFilterType<F>`. `matches` is built inside `RegisterEvent<T>` (where `T` is known), so it can cast the type-erased event back to `T` and compare `getter( event ) == filter.value` for every filter.
- **Converters** are registered per field type, as lambdas that capture whatever context they need (ECS registry, prefab table, ...):
  ```
  manager.RegisterFilterType<EntityTypeId>( [&]( std::string_view inText, EntityTypeId& outValue )
      { return prefabs.Find( inText, outValue ); } );
  ```
  A field whose type has no registered converter is an error at registration. Unknown text (`target="wolff"`) is an error at load.
- Conversion happens once, at load time. XML text is turned into the value the struct holds, so runtime matching is plain value comparison.
- Filters should use stable data ids (entity type, prefab, tag) rather than runtime entity instance ids. "The player" or a specific NPC, if needed, is resolved when the quest starts, not when the XML is loaded.
- Matching (equality): an event matches an objective if its type is the objective's type and, for every filter, the getter's value equals the filter value. Fields not listed are ignored; an objective with no filters matches every event of its type.
- Objective XML: reserved attributes are `id`, `type`, `count`, `optional`. Every other attribute is a filter, e.g. `<Objective id="kill_wolves" type="EnemyKilled" target="wolf" count="5"/>`.
- `optional="true"` on an objective means it does not count toward stage completion.
- `ObjectiveDef` stores the resolved registry entry (not a string), and filters as `{ field, value }` with values already converted. `next` is resolved to a stage index at load.
- Range or comparison checks (level requirements, distances) are out of scope until a quest needs them; the extension point is a game-provided predicate hook run after the equality filters.
- No scripting. New events, conditions and actions are added in C++ and registered.
- The editor is built last, on top of a working runtime.
- Meta folders: `Core/Meta/RTTI` holds type identity (`TypeIndex<T>()`, shared with the bus; reuse the ECS component type id if one exists). `Core/Meta/Reflection` is created when its first real code is written (field registration), and depends on RTTI one-way.

## Example quest file (`wolves_of_the_forest.xml`)
```xml
<Quest id="wolves_of_the_forest" title="Wolves of the Forest">

  <Stage id="hunt" next="report">
    <Description>Kill 5 wolves in the forest.</Description>
    <Objective id="kill_wolves" type="EnemyKilled" target="wolf" count="5"/>
    <Objective id="find_den"    type="AreaEntered" target="wolf_den" count="1" optional="true"/>
  </Stage>

  <Stage id="report" next="done">
    <Description>Bring the pelts back to the hunter.</Description>
    <Objective id="collect_pelts" type="ItemPickedUp"     target="wolf_pelt"     count="3"/>
    <Objective id="talk_hunter"   type="DialogueFinished" target="hunter_report" count="1"/>
  </Stage>

  <Stage id="done" final="true">
    <Description>The hunter thanks you.</Description>
  </Stage>

</Quest>
```
A second quest is a second file. A final stage has no `next` and no objectives.

## Phase 0: typed event bus (roadmap item: game-event bus built on `asge::signals::Signal`)
Owner: `EventBus`. Scope: a thin, synchronous, single-threaded layer over the existing signal. No queue, topics, names or history. Independent of quests: any gameplay system can use it.

Pieces:
1. **`EventBus`** with `Emit<T>( T const& )` and `Subscribe<T>( handler )` (returns a connection handle if `Signal` supports disconnect).
2. **Per-type storage**: a map (or vector indexed by type index) from the type key to a type-erased signal holder: a non-template `HolderBase` with a virtual destructor, and `Holder<T>` containing the `Signal<T const&>`. Created on first `Subscribe<T>` / `Emit<T>`; retrieved with `static_cast`, which is safe because the key comes from `T`.
3. **Type key**: `TypeIndex<T>()` from `Core/Meta/RTTI`.

Exit tests:
- a subscriber receives an emitted event of its type
- a subscriber does not receive events of other types
- multiple subscribers to the same type all receive it
- emitting a type with no subscribers is safe
- (if disconnect exists) a disconnected handler no longer receives events

Not in this phase: deferred dispatch, global singleton, event names, quest registry.

Check first in the existing code: does `Signal` support disconnect, how does it pass arguments, and what is its exact template form?

## Phase 1: quest event registry, definitions and loader
Owners: `QuestEventRegistry`, `QuestLoader`, data types.
- Registry: `RegisterEvent<T>( name, fields )` and `RegisterFilterType<F>( converter )` as described in Decisions. Validates names (no duplicate event names, no duplicate field names per event, every field type has a converter).
- `QuestDef`, `StageDef`, `ObjectiveDef` (event entry, filters, count, optional), `next`.
- `QuestLoader`: XML loader, following the conventions of the behaviour tree loader.
- Validation at load: unknown `next`, no final stage, unknown event name, unknown field name for that event, unconvertible filter value.
- Exit: a sample quest loads against a test event type; invalid files fail with clear errors. Matching tests: filter matches when values are equal, ignores extra event fields, fails on a different value, no-filter objective matches all events of its type.

## Phase 2: QuestManager state machine
Owner: `QuestManager`.
- `QuestInstance { state, stage, progress[] }`; states Available / Active / Completed / Failed.
- On event: match against active objectives, increment, complete the stage when all non-optional objectives are done, move to `next`.
- Guard reentrancy: events generated by handlers go into a small internal queue, processed after the current handler returns.
- Exit: headless test of "kill 3 wolves, then talk to the hunter".

## Phase 3: save / load of running quests
Owner: `QuestManager` (functionality, not a new class).
- Serialize instances (quest id, state, stage, progress) and world flags. Definitions are reloaded from XML.
- Exit: round-trip test in the middle of a quest.

## Phase 4: extend the vocabulary
Owners: `QuestManager`, `QuestLoader`, data types.
- Flag store, `Prerequisites`, `FailIf`, conditional `Transition` (branching), `OnEnter` actions (`SetFlag`), `Reward`.
- Exit: a branching quest test with two different endings.

### Proposed XML shapes
These were proposed shapes for Phase 4. See [Implementation status](#implementation-status) for the syntax that loads.

**1. Quest chain** ("start this one after that one is done"):
```xml
<Quest id="the_hunters_trust" title="The Hunter's Trust">
  <Prerequisites>
    <QuestCompleted quest="wolves_of_the_forest"/>
  </Prerequisites>
```
The manager re-checks locked quests whenever a quest completes, so this one becomes `Available` right after the wolves quest finishes.

**2. A flag set by the player's choices:**
```xml
<!-- in the quest "wolves_of_the_forest", final stage -->
<Stage id="done" final="true">
  <OnEnter>
    <SetFlag name="hunter_trusts_you" value="true"/>
  </OnEnter>
</Stage>

<!-- in another quest -->
<Prerequisites>
  <Flag name="hunter_trusts_you" value="true"/>
</Prerequisites>
```
Flags are how quests and the rest of the game communicate without knowing each other.

**3. A requirement from the game** (level, registered by the game):
```xml
<Prerequisites>
  <MinLevel value="5"/>
</Prerequisites>
```

**4. Several conditions together.** All of them must hold by default (AND):
```xml
<Prerequisites>
  <QuestCompleted quest="lost_ring"/>
  <Flag name="met_hunter" value="true"/>
  <MinLevel value="3"/>
</Prerequisites>
```
For "either one", a wrapper such as `<AnyOf> ... </AnyOf>` could be added later if you need it.

**5. Failing a quest** when something goes wrong:
```xml
<FailIf>
  <Event type="NpcDied" target="hunter"/>
</FailIf>
```
This works like an objective's filters, but when it matches, the quest moves to `Failed` instead of progressing.

**6. Branching, where a choice sends the quest to different stages:**
```xml
<Stage id="decide" next="complete">
  <Objective id="talk" type="DialogueFinished" target="hunter_report" count="1"/>
  <Transition if="flag:spared_pup" goto="mercy_end"/>
</Stage>
<Stage id="mercy_end" final="true"> ... </Stage>
<Stage id="complete"  final="true"> ... </Stage>
```
After the objectives finish, the transitions are checked in order. The first one whose condition holds wins, and if none holds the stage uses `next`.

**Reading these together:** a prerequisite decides *whether a quest can start*, `OnEnter` and `SetFlag` change the world, `FailIf` ends a quest early, and `Transition` picks the *path* inside a quest. All of them use the same two ingredients: events (what happened) and flags (what's true now).

Here is a full XML example

```xml
<Quest id="the_hunters_trust" title="The Hunter's Trust"
       repeatable="false">                                  <!-- later: repeatable / cooldown / hidden -->

  <!-- ===== Phase 4: when can this quest start? Top level = all must hold (AND) ===== -->
  <Prerequisites>
    <QuestCompleted quest="wolves_of_the_forest"/>

    <Not>
      <QuestCompleted quest="the_poachers_deal"/>
    </Not>

    <!-- OR: at least one of these must hold -->
    <AnyOf>
      <Flag name="met_hunter" value="true"/>                <!-- either you already know him... -->
      <MinLevel value="5"/>                                 <!-- ...or you are strong enough to be noticed -->
    </AnyOf>
  </Prerequisites>

  <!-- ===== Phase 4: taking this quest locks the rival one ===== -->
  <Excludes quest="the_poachers_deal"/>

  <!-- ===== Phase 4: any of these events fails the quest while it is active ===== -->
  <FailIf>
    <Event type="NpcDied" target="hunter"/>
  </FailIf>

  <!-- ===== Stage 1: parallel objectives, one optional (Phase 1) ===== -->
  <Stage id="track" next="decide">
    <Description>Track the wolf pack through the forest.</Description>
    <Objective id="kill_wolves" type="EnemyKilled" target="wolf"      count="5"/>
    <Objective id="find_pelts"  type="ItemPickedUp" target="wolf_pelt" count="3"/>
    <Objective id="find_den"    type="AreaEntered" target="wolf_den"  count="1" optional="true"/>
  </Stage>

  <!-- ===== Stage 2: branching on a choice (Phase 4) ===== -->
  <Stage id="decide" next="complete">
    <Description>Tell the hunter what you found.</Description>
    <Objective id="talk_hunter" type="DialogueFinished" target="hunter_report" count="1"/>

    <Transition goto="mercy_end">
      <Flag name="spared_pup" value="true"/>
    </Transition>
  </Stage>

  <!-- ===== Final stages ===== -->
  <Stage id="mercy_end" final="true">
    <Description>The hunter respects your mercy.</Description>
    <OnEnter>
      <SetFlag name="hunter_trusts_you" value="true"/>
      <SetFlag name="wolves_befriended" value="true"/>
    </OnEnter>
    <Reward xp="150" item="wolf_pup_companion"/>
  </Stage>

  <Stage id="complete" final="true">
    <Description>The hunter thanks you.</Description>
    <OnEnter>
      <SetFlag name="hunter_trusts_you" value="true"/>
    </OnEnter>
    <Reward xp="100" gold="50" item="hunter_bow"/>
  </Stage>

</Quest>
```

## Phase 5: quest editor
Status: proposed design, not yet approved or started. It replaces the earlier form-based panel plan and goes straight to the final shape.

### Goal
Author a whole quest set in `asge-editor`: quests, stages, objectives, transitions, conditions and flags. The editor stays independent of the game's C++ types: it never needs the game's events, actions or conditions to be compiled in.

### The problem
Events, name tables, actions and conditions are registered in game C++, which the editor does not run. So the editor cannot fill its dropdowns from the registry, and cannot run `QuestSetLoader` as it is.

### Decisions
**1. The editor has its own model of the files.** It does not edit `QuestSet` / `QuestDef`. The Animation Graph editor already works this way (`AnimMachineDoc`). This is needed even with the game's types available, because `QuestSetLoader`:
- stops at the first error,
- rejects a half-finished quest, which an editor must be able to open and save,
- turns names into indices and folds `<Not>` into a flag on its child.

**2. The vocabulary is declared by hand in a file.** It describes what the game registered:

```xml
<QuestVocabulary>
  <Event name="EnemyKilled">
    <Field name="target" values="wolf,bear,hunter"/>
  </Event>
  <Action name="give_reward"/>
  <Condition name="MinLevel">
    <Arg name="value"/>
  </Condition>
</QuestVocabulary>
```

`values` is optional: with it the editor shows a dropdown, without it a text box.

**3. Validation rules are not written twice.** The loader asks the registry only four things: the fields of an event, whether a filter value is valid, whether an action exists and whether a condition exists. Put those four behind a small interface. `QuestEventRegistry` implements it for the game, the editor implements it from the vocabulary file, and the same loader validates both.

**4. Generated projects register before loading.** The loader validates against the registry, so every registration must exist before the quest set is loaded, and after the content the registrations refer to (for example the prefab table behind a name table). The generated C++ project gets a `RegisterQuests( QuestManager& )` function in its own file, filled in by the user, and the generated startup calls it in this order: create the manager, load content, `RegisterQuests`, load the quest set, start quests. An "unknown event" error from the loader says the name may not be registered yet.

### What this costs
- The vocabulary file can fall behind the C++ code. The editor then reports no problem and the game fails at load with "unknown event". This is accepted because it fails loudly. The game could later export the same format from its registry, with no change to the editor.
- A field without `values` cannot be checked in the editor, so `level="abc"` is only caught when the game loads.
- Saving from the editor drops XML comments written by hand.
- The loader reports one error per quest.

### The window
A large floating window like Animation Graph, opened from the Asset Browser on a quest set file. One window edits the whole set, because prerequisites and `Excludes` link quests to each other.

```text
+ Quest Editor - questset.xml * ------------------------------------------+
| [New quest] [Save] [Save All]                                           |
+--------------+-----------------------------------+----------------------+
| QUESTS       | The Hunter's Trust                | STAGE: decide        |
|  Wolves      |                                   | Description [______] |
| >Hunter's    |  [track]-->[decide]--next-->[complete]                   |
|  Poacher     |                +--(1)-->[mercy_end]| Objectives   [+]    |
|              |                                   | On enter     [+]     |
| FLAGS    [+] |                                   | Transitions  [^v]    |
|  spared_pup  |                                   |  (1) -> mercy_end    |
|  trusts_you  |                                   |    Flag spared_pup   |
|              |                                   |    MinLevel 3        |
+--------------+-----------------------------------+----------------------+
| PROBLEMS  the_poachers_deal: stage "deliver" has no objective           |
+-------------------------------------------------------------------------+
```

| Area | Content |
|---|---|
| Left | The quests of the set and its flags |
| Centre | The stage graph. `next` is a solid arrow; transitions are numbered in the order they are checked |
| Right | Whatever is selected. With nothing selected, the quest: title, prerequisites, `Excludes`, `FailIf`. Conditions are an editable tree |
| Bottom | Problems reported by the loader |

Events, targets, actions, conditions, flags and quest and stage names are picked from lists, not typed.

### Order of work
1. Engine: the vocabulary interface, with the loader taking it instead of `QuestEventRegistry`.
2. Editor: read the vocabulary file, and read and write quest sets and quests in the editor's model. Test: open and save the demo set, then load it in the game.
3. Editor: the window, with the quest list, inspector and problems.
4. Editor: the stage graph.

Node positions go in a `.layout` file next to each quest file, as Animation Graph does.

The writer must put one XML element per line, because the engine's parser does not read more.

Exit: a quest set opens in the editor, is changed, saved, and loads in the engine.

### Differences from the design
- The window opens from **Designer > Quest** (New, Open, Save All, Load Vocabulary), not from the Asset Browser.
- Quest paths in a set are virtual. When the file system does not resolve one, the editor looks for a parent folder of the set named like the first path segment.
- The vocabulary is `questvocabulary.xml` next to the set. A new set starts from a starter vocabulary, and **Load Vocabulary** picks another file.
- The editor opens only the root element each reader expects, so a vocabulary cannot be opened as a quest set.
- A quest created in the editor is saved as `<id>.xml`; a quest already on disk keeps its file name.
- The graph replaces the stage list: stages are added and deleted from the graph's context menus.

- The vocabulary file can be written from the game's registry with `QuestEventRegistry::ExportVocabulary`. It lists names only: value lists and condition arguments are added by hand.
- A `.asgeproject` names its quest set with a top-level `QuestSet` (virtual path), set from **Designer > Quest > Use as Project Quest Set**. Only then does the generated C++ project get a `QuestManager`, a user-owned `states/RegisterQuests.cpp` (Decision 4) and `Quests()` in its states.

### Remaining
- Build a generated project with a quest set, to check the generated code compiles.

### To decide
- Whether the generator also writes the `Register` stubs from the vocabulary file.
- Whether fields need a `type` (number, bool) so the editor can check values that have no list.

## Future steps (add only when a specific problem appears)

### Event side
1. **Queued dispatch.** Events are pushed to a queue and delivered once per frame at a fixed point. Add on reentrancy bugs, or when events must be emitted from the thread pool.
2. **Event history and debug logging.** Ring buffer of recent events for tests and for answering "why didn't my quest progress?". Cheap once a queue exists.
3. **Other consumers.** Achievements, audio triggers, tutorials, UI notifications subscribe to the same typed bus without changes to it.
4. **Debug names for event types.** Optional, for logging and diagnostics.

### Quest side
- Predicate hook for range / comparison checks.
- Timed, repeatable (with cooldown) and escort modifiers, built from existing primitives (a timer event, `FailIf`, a `repeatable` attribute).
- Hidden / auto-start quests (`StartOn` trigger).
- Quest chains via flags set at the end of one quest and read as prerequisites by the next.
- Node graph view in the editor, if the form UI gets painful for branching quests.
- Lua (or similar) scripting, only if the data-only vocabulary becomes a bottleneck.

### Event matching performance
Today every registered event walks every quest instance; for each objective of an active quest's current stage, `QuestEventRegistry::Matches` compares the event name as a string, looks the event up by name, finds each filter's field by name, looks up its filter type and, for numbers, re-parses the filter text. That is O(quests × objectives × filters) with string work at every step. At realistic sizes (tens of active quests, a few objectives, 0–2 filters, a few quest events per frame) this is microseconds, so nothing is done yet. Profile `HandleQuestEvent` in a real game first; optimize in this order, only if it shows up:

1. **Resolve at load time.** The loader stores what matching keeps looking up: the objective's event as a pointer to its registry entry, each filter's `FieldInfo` and filter type as pointers, and number filters already parsed. `OnEvent` passes the entry pointer instead of the name. Matching becomes pointer and typed comparisons: no string compares, hashing or parsing per event. Moderate change, mostly `ObjectiveDef` filters and the loader.
2. **Event → objective index.** The manager keeps, per event, the (instance, objective) pairs of active quests' current stages, updated in `Start`, `AdvanceStage` and `LoadProgress` (the only places a current stage changes). An event then touches only the objectives listening for it, O(listeners × filters). Worth it with many active quests; the cost is bookkeeping that must stay in sync with every stage change.
3. **Skip unwanted dispatch.** With the index, the registry can skip `OnEvent` for event types no active objective uses. Small add-on to step 2.

# Quest system plan (ASGE)

## Decisions
- Quests are data-driven: XML definitions, loaded into `QuestDef` structs.
- Each quest is a stage-based state machine; progress is advanced by events.
- **The event bus is typed and generic via templates.** The engine knows no game events. A game event is a plain C++ struct defined by the game, with real field types (e.g. `struct EnemyKilled { EntityTypeId mTarget; EntityId mKiller; };`). No hashes or string ids in gameplay code.
- Bus API: `Emit<T>( T const& )` and `Subscribe<T>( handler )`. One `Signal<T const&>` per event type, stored by type. The C++ type is the key; the bus derives an internal index from it (a counter assigned on first use per `T`, or `std::type_index`). Game code never defines event ids.
- **Quest layer bridge.** The quest XML refers to events by name (`type="EnemyKilled" target="wolf"`), and C++ cannot read a field by name. So the game registers each quest-visible event once: event name plus named field getters, e.g. `questEvents.Register<EnemyKilled>( "EnemyKilled", { { "target", &EnemyKilled::mTarget }, { "killer", &EnemyKilled::mKiller } } )`. The registration subscribes the quest manager to that type on the typed bus, stores the field names and getters, and gives the loader and editor the list of valid event names and fields. Events not used by quests need no registration.
- Hashed names (`NameId`) and a generic event form exist **only inside the quest layer**, to represent XML names. They do not appear in gameplay code or in the bus.
- Matching (quest layer, equality): an objective has a registered event `type` and a set of `field=value` filters. An event matches if its type is the objective's type and, for every filter, the registered getter for that field returns a value equal to the filter value. Fields not listed in the filters are ignored; an objective with no filters matches every event of its type.
- Working assumption: quest-visible fields expose a comparable value (ids, enums, ints; e.g. a 32-bit value), and the game provides the conversion from XML text (`"wolf"`) to that value (e.g. a name-to-id lookup for entity types).
- Objective XML: reserved attributes are `id`, `type`, `count`, `optional`. Every other attribute is a filter, e.g. `<Objective id="kill_wolves" type="EnemyKilled" target="wolf" count="5"/>`.
- `optional="true"` on an objective means it does not count toward stage completion.
- Range or comparison checks (level requirements, distances) are out of scope until a quest needs them; the extension point is a game-provided predicate hook run after the equality filters.
- No scripting. New events, conditions and actions are added in C++ and registered.
- The editor is built last, on top of a working runtime.

## Engine / game split
- **Engine:** the typed `EventBus`, the quest event registry mechanism, `QuestManager` (state machine, counters, stage progression), matching, XML loader, save/load.
- **Game:** the event structs, the code that emits them (combat, inventory, triggers), the registrations of quest-visible events and fields, the name-to-value conversions for XML text, the quest XML files, rewards and flags that touch game state, and later the editor's registry contents.
- Nothing in the engine mentions a specific event name.

## Phase 0: typed event bus (roadmap item: game-event bus built on `asge::signals::Signal`)
Scope: a thin, synchronous, single-threaded layer over the existing signal. No queue, topics, names or history. Independent of quests: any gameplay system can use it.

Pieces:
1. **`EventBus`** with `Emit<T>( T const& )` and `Subscribe<T>( handler )` (returns a connection handle if `Signal` supports disconnect).
2. **Per-type storage**: a map from the type key to a type-erased `Signal<T const&>`, created on first `Subscribe<T>` / `Emit<T>`.
3. **Type key**: internal counter per `T` (`static` index assigned on first use) or `std::type_index`.

Exit tests:
- a subscriber receives an emitted event of its type
- a subscriber does not receive events of other types
- multiple subscribers to the same type all receive it
- emitting a type with no subscribers is safe
- (if disconnect exists) a disconnected handler no longer receives events

Not in this phase: deferred dispatch, global singleton, event names, quest registry.

Check first in the existing code: does `Signal` support disconnect, and how does it pass arguments? This shapes the `Subscribe<T>()` signature.

## Phase 1: quest event registry, definitions and loader
- **Quest event registry**: `Register<T>( name, fields )` as described in Decisions. It validates names (no duplicate event names, no duplicate field names per event).
- `QuestDef`, `StageDef`, `ObjectiveDef` (event type, filters, count, optional), `next`.
- XML loader, following the conventions of the behaviour tree loader.
- Validation at load: unknown `next`, no final stage, unknown event name, unknown field name for that event, unconvertible filter value.
- Exit: a sample quest loads against a test event type; invalid files fail with clear errors. Matching tests: filter matches when values are equal, ignores extra event fields, fails on a different value, no-filter objective matches all events of its type.

## Phase 2: QuestManager state machine
- `QuestInstance { state, stage, progress[] }`; states Available / Active / Completed / Failed.
- On event: match against active objectives, increment, complete the stage when all non-optional objectives are done, move to `next`.
- Guard reentrancy: events generated by handlers go into a small internal queue, processed after the current handler returns.
- Exit: headless test of "kill 3 wolves, then talk to the hunter".

## Phase 3: save / load
- Serialize instances only (id, state, stage, progress). Definitions are reloaded from XML.
- Exit: round-trip test in the middle of a quest.

## Phase 4: extend the vocabulary
- Flag store, `Prerequisites`, `FailIf`, conditional `Transition` (branching), `OnEnter` actions (`SetFlag`), `Reward`.
- Exit: a branching quest test with two different endings.

## Phase 5: editor panel
- The quest event registry already provides event names and field names; add equivalent registries for conditions and actions, with field kinds that decide the widget (dropdown of valid ids, text, number). The engine provides the registration mechanism; the game fills it in.
- Form-based panel: stage list, objective rows with event-type dropdowns, live validation.
- Save and load through the same serializer as the runtime.
- Exit: the Phase 2 quest authored in the editor runs unchanged.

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

## Open questions
- Do the existing signals support disconnect? If not, the quest manager stays subscribed and ignores events that no active objective matches.
- How should the bus store type-erased signals per type (map keyed by type index holding a base class pointer, or similar)?
- Is there already a flag / world-state store, or does Phase 4 create it?
- Where do the bus and the quest manager live (e.g. `Core/Events` for the bus, and the quest manager next to it or in a separate engine-level gameplay module)?
- What is the common comparable value for quest-visible fields (32-bit id?) and where do the XML text conversions live?

## Quest Example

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
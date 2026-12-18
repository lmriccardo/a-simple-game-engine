"""Inline SVG diagrams for the theory pages.

Colours and fonts come from classes in style.css (`.diagram .d-*`), which read the
site's CSS variables, so the figures follow the light/dark toggle. Names and
relationships are checked against src/ASGE (Application::Run, Game::Update, the
#include graph between the Core/Video/Input/Audio/Events/Game/Application folders).
The viewBox is 760 wide to fit the article column; min-width 640 keeps text legible
on phones, where the figure scrolls inside its own box.
"""

GAME_LOOP = """<figure class="diagram">
<div class="diagram-scroll">
<svg viewBox="0 0 760 292" role="img" aria-labelledby="gl-title gl-desc" style="min-width:640px">
<title id="gl-title">One frame of the ASGE game loop</title>
<desc id="gl-desc">Five steps run in order every frame: advance the clock, read input, update, render and present, then the loop returns to the first step.</desc>
<defs>
<marker id="gl-arrow" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="8" markerHeight="8" orient="auto"><path d="M0 0L10 5L0 10z" class="d-head"/></marker>
<marker id="gl-arrow-b" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="8" markerHeight="8" orient="auto"><path d="M0 0L10 5L0 10z" class="d-head-b"/></marker>
</defs>
<path class="d-arrow" d="M138 92H166" marker-end="url(#gl-arrow)"/>
<path class="d-arrow" d="M290 92H318" marker-end="url(#gl-arrow)"/>
<path class="d-arrow" d="M442 92H470" marker-end="url(#gl-arrow)"/>
<path class="d-arrow" d="M594 92H622" marker-end="url(#gl-arrow)"/>
<path class="d-arrow d-dash d-b" d="M684 128V196Q684 204 676 204H84Q76 204 76 196V132" marker-end="url(#gl-arrow-b)"/>
<rect x="316" y="194" width="128" height="20" class="d-mask"/>
<text x="380" y="208" text-anchor="middle" class="d-sub">next frame</text>
<rect x="14" y="56" width="124" height="72" rx="6" class="d-node"/>
<text x="76" y="88" text-anchor="middle" class="d-name">Advance clock</text>
<text x="76" y="108" text-anchor="middle" class="d-sub">Tick()</text>
<rect x="166" y="56" width="124" height="72" rx="6" class="d-node"/>
<text x="228" y="88" text-anchor="middle" class="d-name">Read input</text>
<text x="228" y="108" text-anchor="middle" class="d-sub">NewFrame()</text>
<rect x="318" y="56" width="124" height="72" rx="6" class="d-node d-focal"/>
<text x="380" y="88" text-anchor="middle" class="d-name">Update</text>
<text x="380" y="108" text-anchor="middle" class="d-sub">Update(dt)</text>
<rect x="470" y="56" width="124" height="72" rx="6" class="d-node"/>
<text x="532" y="88" text-anchor="middle" class="d-name">Render</text>
<text x="532" y="108" text-anchor="middle" class="d-sub">Render()</text>
<rect x="622" y="56" width="124" height="72" rx="6" class="d-node"/>
<text x="684" y="88" text-anchor="middle" class="d-name">Present</text>
<text x="684" y="108" text-anchor="middle" class="d-sub">Present()</text>
<rect x="14" y="248" width="14" height="14" rx="2" class="d-node d-focal"/>
<text x="36" y="260" class="d-sub">your game logic runs here</text>
<path class="d-arrow d-dash d-b" d="M280 255H316"/>
<text x="326" y="260" class="d-sub">the loop repeats</text>
</svg>
</div>
<figcaption>One frame of <code>Application::Run()</code>. ASGE uses a variable timestep: one <code>Update</code> per frame, with the scaled delta time.</figcaption>
</figure>"""

LAYERS = """<figure class="diagram">
<div class="diagram-scroll">
<svg viewBox="0 0 760 420" role="img" aria-labelledby="ly-title ly-desc" style="min-width:640px">
<title id="ly-title">ASGE engine layers</title>
<desc id="ly-desc">Four layers stacked top to bottom: Application, Game, a row of subsystems (Video, Input, Audio, Events) and Core. Each layer uses the ones below it.</desc>
<defs>
<marker id="ly-arrow" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="8" markerHeight="8" orient="auto"><path d="M0 0L10 5L0 10z" class="d-head"/></marker>
</defs>
<path class="d-arrow" d="M30 36V348" marker-end="url(#ly-arrow)"/>
<rect x="6" y="176" width="48" height="20" class="d-mask"/>
<text x="30" y="190" text-anchor="middle" class="d-sub">uses</text>
<rect x="64" y="24" width="684" height="336" rx="10" class="d-node"/>
<rect x="66" y="110" width="680" height="80" class="d-node d-focal"/>
<path class="d-rule" d="M66 108H746M66 192H746M66 276H746"/>
<text x="82" y="71" class="d-sub">L4</text>
<text x="120" y="72" class="d-name d-lg">Application</text>
<text x="732" y="71" text-anchor="end" class="d-sub">Application&lt;TGame&gt;::Run()</text>
<text x="82" y="155" class="d-sub">L3</text>
<text x="120" y="156" class="d-name d-lg">Game</text>
<text x="732" y="155" text-anchor="end" class="d-sub">states, scenes, systems, assets</text>
<text x="82" y="239" class="d-sub">L2</text>
<text x="120" y="240" class="d-name d-lg">Subsystems</text>
<rect x="250" y="212" width="92" height="44" rx="6" class="d-node"/>
<text x="296" y="239" text-anchor="middle" class="d-name">Video</text>
<rect x="354" y="212" width="92" height="44" rx="6" class="d-node"/>
<text x="400" y="239" text-anchor="middle" class="d-name">Input</text>
<rect x="458" y="212" width="92" height="44" rx="6" class="d-node"/>
<text x="504" y="239" text-anchor="middle" class="d-name">Audio</text>
<rect x="562" y="212" width="92" height="44" rx="6" class="d-node"/>
<text x="608" y="239" text-anchor="middle" class="d-name">Events</text>
<text x="82" y="323" class="d-sub">L1</text>
<text x="120" y="324" class="d-name d-lg">Core</text>
<text x="732" y="323" text-anchor="end" class="d-sub">ECS, math, memory, filesystem, time</text>
<rect x="64" y="380" width="14" height="14" rx="2" class="d-node d-focal"/>
<text x="86" y="392" class="d-sub">where your game code lives</text>
</svg>
</div>
<figcaption>Application sits on Game, Game builds on the subsystems, and everything rests on Core. Folders under <code>src/ASGE/</code>.</figcaption>
</figure>"""


# --- helpers for the figures below -------------------------------------------------

def _node(x, y, w, h, name, sub="", focal=False, ghost=False):
    cx, cy = x + w // 2, y + h // 2
    cls = "d-node d-focal" if focal else "d-node d-ghost" if ghost else "d-node"
    out = f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="6" class="{cls}"/>'
    if sub:
        out += f'<text x="{cx}" y="{cy - 4}" text-anchor="middle" class="d-name">{name}</text>'
        out += f'<text x="{cx}" y="{cy + 16}" text-anchor="middle" class="d-sub">{sub}</text>'
    else:
        out += f'<text x="{cx}" y="{cy + 5}" text-anchor="middle" class="d-name">{name}</text>'
    return out


def _legend(y, focal_text, dash_text=None):
    out = (f'<rect x="14" y="{y}" width="14" height="14" rx="2" class="d-node d-focal"/>'
           f'<text x="36" y="{y + 12}" class="d-sub">{focal_text}</text>')
    if dash_text:
        out += (f'<path class="d-arrow d-dash d-b" d="M300 {y + 7}H336"/>'
                f'<text x="346" y="{y + 12}" class="d-sub">{dash_text}</text>')
    return out


def _figure(slug, title, desc, height, body, caption, top=0):
    return f"""<figure class="diagram">
<div class="diagram-scroll">
<svg viewBox="0 {top} 760 {height}" role="img" aria-labelledby="{slug}-title {slug}-desc" style="min-width:640px">
<title id="{slug}-title">{title}</title>
<desc id="{slug}-desc">{desc}</desc>
<defs>
<marker id="{slug}-arrow" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="8" markerHeight="8" orient="auto"><path d="M0 0L10 5L0 10z" class="d-head"/></marker>
<marker id="{slug}-arrow-b" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="8" markerHeight="8" orient="auto"><path d="M0 0L10 5L0 10z" class="d-head-b"/></marker>
</defs>
{body}
</svg>
</div>
<figcaption>{caption}</figcaption>
</figure>"""


def _arrow(slug, d, teal=False, dash=False):
    cls = "d-arrow" + (" d-b" if teal else "") + (" d-dash" if dash else "")
    suffix = "-b" if teal else ""
    return f'<path class="{cls}" d="{d}" marker-end="url(#{slug}-arrow{suffix})"/>'


# --- ECS: Registry -> View -> System ---------------------------------------------

ECS = _figure(
    "ecs", "How the ECS Registry feeds a system",
    "The Registry owns an entity allocator and one component pool per type. A View iterates the pools that hold the requested components and hands the matching entities to a system.",
    280,
    '<rect x="14" y="24" width="330" height="224" rx="10" class="d-node"/>'
    '<text x="32" y="52" class="d-name d-lg">Registry</text>'
    '<text x="332" y="50" text-anchor="end" class="d-sub">the single entry point</text>'
    + _node(34, 68, 290, 64, "Entity allocator", "index + generation")
    + _node(34, 152, 290, 76, "Component pool, one per type", "sparse array to dense array", focal=True)
    + _arrow("ecs", "M324 190H372Q380 190 380 182V164Q380 156 388 156H404")
    + _node(404, 104, 140, 72, "View", "View&lt;Ts...&gt;")
    + _arrow("ecs", "M544 140H604")
    + _node(604, 104, 142, 72, "System", "MovementSystem")
    + _legend(256, "where components live"),
    "A view iterates the smallest pool among the requested types and filters the rest. Systems keep no state of their own.",
)

# --- Events and signals: two separate paths ---------------------------------------

EVENTS = _figure(
    "ev", "System events and signals in ASGE",
    "Top lane: an SDL event is translated once into a SystemEvent, then forwarded to the input system and to Game::OnSystemEvent. Bottom lane: a gameplay system emits a Signal, which calls every connected slot.",
    324,
    '<text x="14" y="26" class="d-lane">From the OS</text>'
    + _node(14, 68, 120, 64, "SDL event")
    + _arrow("ev", "M134 100H170")
    + _node(170, 68, 140, 64, "SystemEvent", "std::variant", focal=True)
    + _arrow("ev", "M310 84H370Q378 84 378 76V72Q378 64 386 64H420")
    + _arrow("ev", "M310 116H370Q378 116 378 124V128Q378 136 386 136H420")
    + _node(420, 36, 326, 56, "Input system", "gets each event first")
    + _node(420, 108, 326, 56, "Game::OnSystemEvent", "TryGet&lt;SystemKeyboardEvent&gt;()")
    + '<path class="d-rule" d="M14 188H746"/>'
    + '<text x="14" y="214" class="d-lane">Your own code</text>'
    + _node(14, 232, 160, 64, "Gameplay system", "Emit(10)")
    + _arrow("ev", "M174 264H250")
    + _node(250, 232, 160, 64, "Signal&lt;int&gt;", "Connect()")
    + _arrow("ev", "M410 264H486")
    + _node(486, 232, 260, 64, "Slot", "void(int), for example the HUD")
    + _legend(304, "where SDL types stop"),
    "System events carry what the OS reports; signals are for your own code to announce things.",
)

# --- Scenes: file <-> serializer <-> registry <-> snapshots ------------------------

SCENES = _figure(
    "sc", "How ASGE loads, saves and switches scenes",
    "A scene file is read by the SceneSerializer into the single active Registry. Switching scenes stores the active registry as an in-memory snapshot and restores it later without re-reading the file.",
    216,
    _node(8, 56, 124, 72, "Scene file", ".asgescene")
    + _node(220, 56, 124, 72, "Serializer", "SceneSerializer")
    + _node(432, 56, 124, 72, "Registry", "active scene", focal=True)
    + _node(644, 56, 108, 72, "Snapshots", "in memory")
    + _arrow("sc", "M132 80H220") + _arrow("sc", "M220 104H132", dash=True, teal=True)
    + _arrow("sc", "M344 80H432") + _arrow("sc", "M432 104H344", dash=True, teal=True)
    + _arrow("sc", "M556 80H644") + _arrow("sc", "M644 104H556", dash=True, teal=True)
    + '<text x="176" y="68" text-anchor="middle" class="d-sub">LoadScene</text>'
    + '<text x="176" y="124" text-anchor="middle" class="d-sub">SaveScene</text>'
    + '<text x="388" y="68" text-anchor="middle" class="d-sub">populate</text>'
    + '<text x="388" y="124" text-anchor="middle" class="d-sub">write</text>'
    + '<text x="600" y="68" text-anchor="middle" class="d-sub">snapshot</text>'
    + '<text x="600" y="124" text-anchor="middle" class="d-sub">restore</text>'
    + _legend(176, "the one live Registry", "going back"),
    "<code>SceneManager</code> owns the live registry and the snapshots, so switching back to a visited scene is instant.",
)

# --- Physics: the collision pipeline ----------------------------------------------

PHYSICS = _figure(
    "ph", "The ASGE collision pipeline",
    "Each frame the QuadTree broad phase finds candidate pairs, the narrow phase tests them exactly, and the result splits into solid pairs that are pushed apart and trigger pairs that fire events after the walk.",
    236,
    _node(14, 56, 136, 72, "Broad phase", "QuadTree", focal=True)
    + _arrow("ph", "M150 92H170")
    + _node(170, 56, 136, 72, "Find pairs", "ForEachPair")
    + _arrow("ph", "M306 92H326")
    + _node(326, 56, 136, 72, "Narrow phase", "PenetrationVector")
    + _arrow("ph", "M462 80H482Q490 80 490 72V68Q490 60 498 60H514")
    + _arrow("ph", "M462 104H482Q490 104 490 112V140Q490 148 498 148H514")
    + _node(514, 28, 232, 64, "Push apart", "Solid: mass-weighted")
    + _node(514, 116, 232, 64, "Trigger events", "Enter/Stay/Exit after the walk")
    + _legend(204, "rebuilt every frame"),
    "Gravity and movement run first. Pairs whose layer and mask do not match, or whose resolution is Unknown, are skipped in the narrow phase.",
)

# --- Rendering: everything above talks to IRenderer --------------------------------

RENDERING = _figure(
    "rd", "How a frame reaches the screen",
    "Game::Render runs the render pipeline, which draws through the IRenderer interface. The only backend today is SDL; OpenGL, Vulkan and DirectX are possible future backends. The Camera transforms every draw call.",
    300,
    _node(398, 12, 140, 56, "Camera", "SetCamera()")
    + _arrow("rd", "M468 68V96")
    + _node(14, 96, 140, 72, "Game::Render", "once per frame")
    + _arrow("rd", "M154 132H206")
    + _node(206, 96, 140, 72, "Render pipeline", "sprites, Y-sort")
    + _arrow("rd", "M346 132H398")
    + _node(398, 96, 140, 72, "IRenderer", "Clear, Draw*", focal=True)
    + _arrow("rd", "M538 132H590")
    + _node(590, 96, 140, 72, "SDL backend", "the only one yet")
    + _arrow("rd", "M468 168V224Q468 232 476 232H590", teal=True, dash=True)
    + _node(590, 204, 140, 56, "Future backends", "OpenGL, Vulkan", ghost=True)
    + _legend(276, "the interface everything uses", "possible later"),
    "Everything above <code>IRenderer</code> talks to the interface, so a new backend would not touch game code.",
)

# --- Assets: path-keyed cache over the VFS ---------------------------------------

ASSETS = _figure(
    "as", "How the AssetManager loads an asset",
    "Your code asks the AssetPool for a virtual path. On a cache hit the pool returns the existing asset. On a miss the path is resolved through the VirtualFileSystem, decoded, stored in the pool and returned.",
    226,
    _node(14, 96, 140, 72, "Your code", "GetImage(path)")
    + _arrow("as", "M154 132H250")
    + _node(250, 96, 140, 72, "AssetPool", "path-keyed cache", focal=True)
    + _arrow("as", "M390 132H506")
    + '<text x="448" y="122" text-anchor="middle" class="d-sub">hit</text>'
    + _node(506, 96, 140, 72, "Asset", "Asset&lt;Image&gt;")
    + _arrow("as", "M320 168V204", teal=True, dash=True)
    + '<text x="332" y="190" class="d-sub">miss</text>'
    + _node(240, 204, 160, 48, "VirtualFileSystem", "")
    + _arrow("as", "M400 228H506", teal=True, dash=True)
    + '<text x="453" y="220" text-anchor="middle" class="d-sub">real path</text>'
    + _node(506, 204, 140, 48, "Decode", "")
    + _arrow("as", "M576 204V172", teal=True, dash=True)
    + '<text x="588" y="192" class="d-sub">cached</text>'
    + _legend(268, "loaded once per path", "only on a miss"),
    "A second <code>GetImage</code> for the same path returns the cached asset without decoding again.",
    top=64,
)

# --- Animation: game code -> Animator -> machine -> clips -> Sprite ----------------

ANIMATION = _figure(
    "an", "How an Animator picks the frame to draw",
    "Game code sets flags and fires triggers on the Animator. The state machine's transitions pick a state, whose clip is looked up in the clip set to get a frame table. The chosen frame is written into the Sprite's source rect. A PathFollow or Velocity supplies the heading that selects a directional variant.",
    252,
    _node(14, 56, 124, 72, "Game code", "SetFlag / Fire")
    + _arrow("an", "M138 92H168")
    + _node(168, 56, 124, 72, "Animator", "flags, triggers")
    + _arrow("an", "M292 92H322")
    + _node(322, 56, 124, 72, "State machine", ".animsm", focal=True)
    + _arrow("an", "M446 92H476")
    + _node(476, 56, 124, 72, "Clip set", ".animset")
    + _arrow("an", "M600 92H630")
    + _node(630, 56, 124, 72, "Sprite", "m_SourceRect")
    + _arrow("an", "M230 176V132", teal=True, dash=True)
    + '<text x="242" y="158" class="d-sub">heading</text>'
    + _node(168, 176, 124, 48, "PathFollow", "or Velocity", ghost=True)
    + _legend(240, "chooses the state", "picks a directional variant"),
    "<code>AnimatorSystem</code> runs the whole chain once per frame for every entity with an <code>Animator</code> and a <code>Sprite</code>.",
    top=40,
)

# --- Input: one event stream, two consumers ----------------------------------------

INPUT = _figure(
    "in", "How input reaches your game state",
    "Each polled SystemEvent goes to the InputSystem, which updates the InputState that your state's Update receives as a read-only reference. The same event also reaches Game::OnSystemEvent.",
    312,
    _node(14, 60, 148, 72, "SystemEvent", "from the poll loop")
    + _arrow("in", "M162 96H208")
    + _node(208, 60, 148, 72, "InputSystem", "ProcessEvent()", focal=True)
    + _arrow("in", "M356 96H402")
    + _node(402, 60, 148, 72, "InputState", "read-only snapshot")
    + _arrow("in", "M550 96H596")
    + _node(596, 60, 148, 72, "State::Update", "Update(dt, input)")
    + _arrow("in", "M88 132V190", teal=True, dash=True)
    + '<text x="100" y="166" class="d-sub">same event</text>'
    + _node(14, 190, 148, 72, "OnSystemEvent", "raw events")
    + _legend(284, "where input is tracked", "the other consumer"),
    "<code>NewFrame()</code> rolls the current snapshot into the previous one before the events are fed in, which is what makes IsKeyPressed true for a single frame.",
)

# --- Audio: component -> system -> stream -> device --------------------------------

AUDIO = _figure(
    "au", "How a sound gets played",
    "Your code sets an AudioSource component to playing. The AudioSystem, last in the frame, starts it on an AudioStream taken from the AudioDevice's pool.",
    184,
    _node(14, 40, 124, 72, "Your code", "PlayAudioSource")
    + _arrow("au", "M138 76H166")
    + _node(166, 40, 124, 72, "AudioSource", "component")
    + _arrow("au", "M290 76H318")
    + _node(318, 40, 124, 72, "AudioSystem", "last system", focal=True)
    + _arrow("au", "M442 76H470")
    + _node(470, 40, 124, 72, "AudioStream", "PutData()")
    + _arrow("au", "M594 76H622")
    + _node(622, 40, 124, 72, "AudioDevice", "32 streams")
    + _legend(148, "runs once per frame"),
    "A source keeps the same stream for its whole lifetime, so replaying it never creates a new one.",
)

# --- Building a game: who writes what, the state stack, scene kinds ----------------

BUILD_STACK = _figure(
    "bg", "What you write and what ASGE provides",
    "main.cpp creates an Application of your Game subclass. The application runs the Game each frame. Your Game subclass extends the engine's Game and creates your states on demand. The engine's state stack calls those states every frame.",
    360,
    '<text x="14" y="36" class="d-lane">Your code</text>'
    '<text x="446" y="36" class="d-lane">ASGE</text>'
    + _node(14, 56, 300, 64, "main.cpp", "Application&lt;MyGame&gt; app( config );")
    + _node(446, 56, 300, 64, "Application&lt;TGame&gt;", "window, input, audio, the loop")
    + _arrow("bg", "M314 88H446")
    + '<text x="380" y="80" text-anchor="middle" class="d-sub">creates</text>'
    + _node(14, 152, 300, 64, "MyGame", "Game&lt;StateId&gt; subclass", focal=True)
    + _node(446, 152, 300, 64, "Game&lt;TStateId&gt;", "systems, scenes, assets")
    + _arrow("bg", "M314 184H446", teal=True, dash=True)
    + '<text x="380" y="176" text-anchor="middle" class="d-sub">extends</text>'
    + _arrow("bg", "M596 120V152")
    + '<text x="604" y="140" class="d-sub">Update, Render</text>'
    + _node(14, 248, 300, 64, "MenuState, LevelState", "IGameState&lt;StateId&gt;")
    + _node(446, 248, 300, 64, "GameStateStack", "Push, Pop, Replace")
    + _arrow("bg", "M164 216V248")
    + '<text x="172" y="236" class="d-sub">CreateState( id )</text>'
    + _arrow("bg", "M596 216V248")
    + '<text x="604" y="236" class="d-sub">owns</text>'
    + _arrow("bg", "M446 280H314")
    + '<text x="380" y="272" text-anchor="middle" class="d-sub">Update, Render</text>'
    + _legend(336, "the class you subclass", "inheritance"),
    "Your code is three things: a state per screen, a <code>Game</code> subclass that builds them, and <code>main.cpp</code>. The loop, the systems and the stack are the engine's.",
)

BUILD_STATES = _figure(
    "bs", "A pause overlay on the state stack",
    "PauseState is pushed on top of LevelState and popped to return. While it is on top, three flags tell the engine what happens to the level below: its gameplay systems are frozen, it is still drawn, and its own Update is not called.",
    380,
    '<text x="14" y="36" class="d-lane">State stack, top first</text>'
    '<text x="330" y="36" class="d-lane">While PauseState is on top, the level below</text>'
    + _node(14, 48, 260, 176, "PauseState", "overlay pushed over a screen", focal=True)
    + _node(330, 48, 416, 48, "is frozen", "PausesBelow(): movement, physics, audio stop")
    + _node(330, 112, 416, 48, "is still drawn", "RendersBelow(): the menu draws over it")
    + _node(330, 176, 416, 48, "skips its own Update()", "BlocksUpdateBelow(), true by default")
    + _arrow("bs", "M274 72H330")
    + _arrow("bs", "M274 136H330")
    + _arrow("bs", "M274 200H330")
    + _node(14, 272, 260, 64, "LevelState", "the screen underneath")
    + _arrow("bs", "M84 272V224")
    + '<text x="92" y="254" class="d-sub">Push(Pause)</text>'
    + _arrow("bs", "M204 224V272", teal=True, dash=True)
    + '<text x="212" y="254" class="d-sub">Pop()</text>'
    + _legend(356, "the state on top", "return to the screen"),
    "Both overlays and plain screens are states; what makes an overlay is these three answers. The overlay's own scene keeps running.",
)

BUILD_KINDS = _figure(
    "bk", "What each scene kind generates",
    "A layer scene generates a SceneLayer controller that a screen loads through AddLayer. A screen scene generates a state on SceneState. An overlay scene generates an OverlayState, which extends SceneState and is pushed over a screen.",
    364,
    '<text x="14" y="36" class="d-lane">Scene kind</text>'
    '<text x="232" y="36" class="d-lane">Generated base</text>'
    '<text x="510" y="36" class="d-lane">At runtime</text>'
    + _node(14, 56, 150, 64, "Layer", "HUD, minimap")
    + _node(232, 56, 210, 64, "SceneLayer", "states/&lt;Name&gt;Layer")
    + _node(510, 56, 236, 64, "Never pushed", "owned by a screen")
    + _arrow("bk", "M164 88H232") + _arrow("bk", "M442 88H510")
    + _node(14, 152, 150, 64, "Screen", "level, menu")
    + _node(232, 152, 210, 64, "SceneState", "states/&lt;Name&gt;State", focal=True)
    + _node(510, 152, 236, 64, "A state id", "Replace( id ) or main scene")
    + _arrow("bk", "M164 184H232") + _arrow("bk", "M442 184H510")
    + _node(14, 248, 150, 64, "Overlay", "pause, dialog")
    + _node(232, 248, 210, 64, "OverlayState", "states/&lt;Name&gt;State")
    + _node(510, 248, 236, 64, "A state id", "Push( id ) over a screen")
    + _arrow("bk", "M164 280H232") + _arrow("bk", "M442 280H510")
    + _arrow("bk", "M337 120V152", teal=True)
    + '<text x="345" y="140" class="d-sub">AddLayer()</text>'
    + _arrow("bk", "M337 248V216", teal=True, dash=True)
    + '<text x="345" y="236" class="d-sub">extends</text>'
    + _legend(340, "the base of every screen", "extends"),
    "The kind is chosen when the scene is created. Layers are attached to screens in the editor; the generated <code>Game.cpp</code> calls <code>AddLayer()</code> for you.",
)


# --- Quests: how the pieces connect, the states, one emitted event ----------------

QUEST_SETUP = _figure(
    "qs", "How the quest system is put together",
    "The loader reads the quest XML files and checks their names against the registry the game filled in. The registry and the loaded quests belong to the QuestManager.",
    300,
    _node(14, 56, 140, 64, "Quest files", "XML")
    + _arrow("qs", "M154 88H216")
    + _node(216, 56, 170, 64, "QuestSetLoader", "checks every name")
    + _arrow("qs", "M386 88H438")
    + _node(438, 56, 308, 64, "QuestManager", "quests, progress, flags", focal=True)
    + _node(14, 176, 140, 64, "Your game", "events, actions")
    + _arrow("qs", "M154 208H216")
    + _node(216, 176, 170, 64, "QuestEventRegistry", "the vocabulary")
    + _arrow("qs", "M301 176V120", dash=True, teal=True)
    + '<text x="311" y="152" class="d-sub">checks against</text>'
    + _arrow("qs", "M386 208H592V120")
    + '<text x="604" y="178" class="d-sub">owned by</text>'
    + _legend(272, "runs the quests"),
    "The game registers its events and actions first; the loader then rejects any quest file that uses a name the registry does not know.",
)

QUEST_STATES = _figure(
    "qt", "The states of a quest",
    "Every quest starts Available. Starting it makes it Active. An Active quest becomes Completed when its final stage is entered, or Failed when a FailIf event matches. Another quest's Excludes can lock an Available quest.",
    268,
    _node(200, 56, 130, 64, "Available", "CanStart()")
    + _node(400, 56, 130, 64, "Active", "counts events", focal=True)
    + _node(650, 20, 96, 60, "Completed")
    + _node(650, 128, 96, 60, "Failed")
    + _node(14, 168, 116, 64, "Locked")
    + _arrow("qt", "M330 88H400")
    + '<text x="365" y="80" text-anchor="middle" class="d-sub">Start()</text>'
    + _arrow("qt", "M530 80H610Q618 80 618 72V58Q618 50 626 50H650")
    + '<text x="600" y="44" text-anchor="end" class="d-sub">final stage entered</text>'
    + _arrow("qt", "M530 96H610Q618 96 618 104V150Q618 158 626 158H650")
    + '<text x="600" y="140" text-anchor="end" class="d-sub">FailIf event matches</text>'
    + _arrow("qt", "M265 120V192Q265 200 257 200H130", dash=True, teal=True)
    + '<text x="280" y="204" class="d-sub">another quest\'s Excludes starts</text>'
    + _legend(244, "running"),
    "A Locked quest cannot be started; Completed and Failed are final.",
)

QUEST_EVENT = _figure(
    "qe", "What happens when a quest event is emitted",
    "The event reaches the registry, which hands it to the manager. For each active quest the manager checks the FailIf events, counts matching objectives, and when the stage is done picks the next stage. After every quest has seen the event, the hooks and OnEnter steps run.",
    332,
    _node(14, 72, 124, 72, "Emit", "bus.Emit(T)")
    + _arrow("qe", "M138 108H166")
    + _node(166, 72, 124, 72, "Registry", "OnEvent")
    + _arrow("qe", "M290 108H318")
    + '<rect x="308" y="44" width="446" height="112" rx="10" class="d-node d-ghost"/>'
    + '<text x="320" y="62" class="d-sub">for each active quest</text>'
    + _node(318, 72, 124, 72, "FailIf?", "event matches")
    + _arrow("qe", "M442 108H470")
    + '<text x="456" y="100" text-anchor="middle" class="d-sub">no</text>'
    + _node(470, 72, 124, 72, "Count", "per objective")
    + _arrow("qe", "M594 108H622")
    + _node(622, 72, 124, 72, "Stage done?", "all at count")
    + _arrow("qe", "M380 144V204", teal=True)
    + '<text x="392" y="180" class="d-sub">yes</text>'
    + _node(318, 204, 124, 72, "Failed", "state set")
    + _arrow("qe", "M684 144V204", teal=True)
    + '<text x="696" y="180" class="d-sub">yes</text>'
    + _node(622, 204, 124, 72, "Next stage", "goto or next")
    + _arrow("qe", "M442 240H470")
    + _arrow("qe", "M622 240H594")
    + _node(470, 204, 124, 72, "Hooks", "and OnEnter", focal=True)
    + _legend(308, "your callbacks run here"),
    "Hooks run only after every quest has seen the event, so an action that emits another event cannot move a quest early. A stage that is not done just waits for the next event.",
)


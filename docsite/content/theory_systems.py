"""Theory pages for the remaining subsystems: concept first, then how ASGE does it.

Type and function names are checked against src/ASGE. Each entry of PAGES is
(slug, title, summary, body-html); `src()` links a header on GitHub.
"""
import html

from _shared import GITHUB_URL, code_card
from content.theory_animation import ANIMATION_BODY
from content.diagrams import PHYSICS as PHYSICS_DIAGRAM, QUEST_EVENT as QUEST_EVENT_DIAGRAM, QUEST_SETUP as QUEST_SETUP_DIAGRAM, QUEST_STATES as QUEST_STATES_DIAGRAM, SCENES as SCENES_DIAGRAM, RENDERING as RENDERING_DIAGRAM, ASSETS as ASSETS_DIAGRAM, INPUT as INPUT_DIAGRAM, AUDIO as AUDIO_DIAGRAM

SRC = f"{GITHUB_URL}/blob/main/src/ASGE"


def src(path: str) -> str:
    return f'<a href="{SRC}/{path}" target="_blank" rel="noopener"><code>{html.escape(path)}</code></a>'


INPUT = """
<h1>Input</h1>
<p class="lede">Input turns raw key and mouse events into answers to the questions gameplay code actually asks:
is it held, did it just go down, how far did the mouse move.</p>

<h2>The concept</h2>
<p>The OS reports <em>events</em> ("key down", "key up"); a game wants <em>state</em>. Engines keep two snapshots,
the current and the previous frame, and derive three queries from them: <strong>down</strong> (held now),
<strong>pressed</strong> (up last frame, down now) and <strong>released</strong> (down last frame, up now). Edge
queries such as "pressed" are what make a jump fire once instead of every frame the key is held.</p>

<h3>Why snapshots?</h3>
<p>Reacting to events directly ("on key down, jump") scatters input handling across the code and makes it hard to ask
state questions such as "is the player holding right?". Polling a per-frame snapshot gives every system one consistent
answer for the whole frame, no matter how many events arrived or in what order, and keeps input code in the update step
where gameplay logic lives.</p>
<h3>Mouse input</h3>
<p>The mouse adds continuous values: a <em>position</em> (where the pointer is now), a <em>delta</em> (how far it moved
this frame) and a <em>scroll</em> amount. Positions are in window space, so converting to world coordinates is the
camera's job. Deltas and scroll must be accumulated across all events in a frame and reset on the next one, otherwise
several small motions in one frame are lost.</p>
<h3>Keys, not characters</h3>
<p>Game controls care about physical keys (a "move left" binding), not the text the key would type. That is why input is
expressed in key codes; remapping then means changing a binding instead of rewriting logic.</p>

<h2>How ASGE does it</h2>
""" + INPUT_DIAGRAM + """
<p><code>asge::input::InputSystem</code> is owned by <code>Application</code> and mirrors <code>VideoSystem</code>'s shape.
Every frame the loop calls <code>NewFrame()</code> to roll the current snapshot into the previous one, then feeds each
polled <code>SystemEvent</code> through <code>ProcessEvent()</code> (see <a href="events-signals.html">Events &amp; signals</a>).
It is not a second event source: <code>InputState</code> simply consumes the same stream that also reaches
<code>Game::OnSystemEvent</code>.</p>
<p>Games never touch the system. Each state's <code>Update</code> receives a read-only
<code>InputState const&amp;</code>:</p>
<ul>
  <li><code>IsKeyDown</code> / <code>IsKeyPressed</code> / <code>IsKeyReleased</code> with a <code>Keycode</code></li>
  <li><code>IsMouseButtonDown</code> / <code>IsMouseButtonPressed</code> / <code>IsMouseButtonReleased</code> with a <code>MouseButton</code> (<code>LEFT</code>, <code>MIDDLE</code>, <code>RIGHT</code>, <code>X1</code>, <code>X2</code>)</li>
  <li><code>GetMousePosition()</code> (window-relative), <code>GetMouseDelta()</code> and <code>GetScrollDelta()</code>, all <code>Float2</code>; the deltas accumulate since the last <code>NewFrame()</code></li>
</ul>
""" + code_card("state.cpp", "cpp", """void Update( float inDeltaTime, asge::input::InputState const& inInput ) override
{
    using asge::input::Keycode;
    using asge::input::MouseButton;

    if ( inInput.IsKeyPressed( Keycode::A ) ) { /* fires on the frame A went down */ }
    if ( inInput.IsKeyDown( Keycode::A ) )    { /* fires every frame A is held */ }

    if ( inInput.IsMouseButtonPressed( MouseButton::LEFT ) )
    {
        auto where = inInput.GetMousePosition();   // asge::math::Float2
    }
}""") + """
<h2>See also</h2>
<p>Source: """ + src("Input/InputSystem.hpp") + ", " + src("Input/InputState.hpp") + """.
<a href="../../examples/input_demo.html">Input demo</a> &middot; <a href="game-loop.html">Game loop &amp; timing</a></p>
"""

RENDERING = """
<h1>Rendering</h1>
<p class="lede">Rendering gets pixels onto a window. ASGE keeps this layer thin: an abstract renderer, a window and
a texture, with SDL3 as the only backend today.</p>

<h2>The concept</h2>
<p>A 2D renderer exposes a small drawing vocabulary (clear, shapes, textures, text) and a way to <em>present</em>
the finished frame. Hiding it behind an interface keeps game code independent of the graphics API, so a different
backend could be added later without touching gameplay. Cameras convert <em>world space</em> (where things are
in the level) into <em>screen space</em> (pixels in the window).</p>

<h3>Immediate versus retained</h3>
<p>An <em>immediate-mode</em> renderer draws what you tell it to, right now, every frame; nothing is remembered between
frames. A retained scene graph keeps objects and draws them for you. Immediate mode is simple and fits 2D games where
the scene is already stored elsewhere (here, in the ECS); the cost is that you submit every draw call yourself each frame.</p>
<h3>Textures and the GPU</h3>
<p>An image decoded in RAM must be <em>uploaded</em> to the GPU before it can be drawn quickly. Uploading is slow, so it
should happen once and the resulting texture be reused, which is the reason textures are cached by the asset layer. Draw
order also matters in 2D: later draws cover earlier ones, so sprites are sorted by layer (and often by their Y position
for a top-down look) before submission.</p>
<h3>Cameras</h3>
<p>A camera is a position and a zoom. Subtracting its position and scaling by the zoom maps a world coordinate onto the
window, and the inverse maps a mouse click back into the world. The same transform lets the renderer skip anything outside
the visible area (<em>culling</em>), which saves draw calls in large levels.</p>

<h2>How ASGE does it</h2>
""" + RENDERING_DIAGRAM + """
<h3>Video system and backends</h3>
<p><code>asge::video::VideoSystem</code> brings up a window and a renderer for a chosen <code>GraphicsBackend</code>
through a factory and hands them out as <code>IWindow&amp;</code> and <code>IRenderer&amp;</code>. Only
<code>GraphicsBackend::SDL</code> exists; OpenGL, Vulkan and DirectX are future possibilities, which is why
everything above this layer talks to the interfaces.</p>

<h3>IRenderer</h3>
<p>The drawing calls are all <code>const</code> methods on <code>IRenderer</code>:</p>
<ul>
  <li><code>Clear</code>, <code>DrawRect</code>, <code>DrawLine</code>, <code>DrawCircle</code> for primitives, then <code>Present()</code> to show the frame.</li>
  <li><code>DrawTexture</code> in several forms: scaled into a rect, at native size, a source sub-rect, plus <code>DrawTexture9Grid</code> (nine-slice scaling), <code>DrawTextureTiled</code> and <code>DrawTextureAffine</code> for arbitrary transforms.</li>
  <li><code>DrawString</code> renders text from a baked <code>media::Font</code> atlas (a fixed ASCII range).</li>
  <li><code>CreateTexture(media::Image const&amp;)</code> uploads pixels and returns a <code>std::unique_ptr&lt;ITexture&gt;</code>.</li>
</ul>
<p>An <code>ITexture</code> reports its <code>Size()</code> and supports a colour modulation (<code>SetColorMod</code>).</p>

<h3>Camera</h3>
<p><code>video::Camera</code> is a 2D world position plus a uniform <code>m_Zoom</code>. <code>IRenderer::SetCamera</code>
makes every following draw call go through it, and helpers such as <code>TransformRect</code> and
<code>VisibleWorldRect</code> convert between world and screen space. The ECS-side rendering (sprites, layers, Y-sort)
is the render pipeline that <code>Game::Render</code> runs each frame.</p>
""" + code_card("render.cpp", "cpp", """// image: an asge::media::Image decoded earlier; color: an asge::graphics::RGBA_Color
auto texture = inRenderer.CreateTexture( image );          // std::unique_ptr<ITexture>

inRenderer.Clear( color );
inRenderer.DrawTexture( *texture, asge::math::Float2{ 32.0f, 32.0f } );   // native size at (32, 32)
inRenderer.Present();""") + """
<h2>See also</h2>
<p>Source: """ + src("Video/VideoSystem.hpp") + ", " + src("Video/Graphics/Renderer.hpp") + ", " + src("Video/Graphics/Camera.hpp") + """.
<a href="../../examples/shapes_demo.html">Shapes demo</a> &middot; <a href="../../examples/texture_demo.html">Texture demo</a> &middot;
<a href="../../examples/camera_demo.html">Camera demo</a> &middot; <a href="math.html">Math</a></p>
"""

AUDIO = """
<h1>Audio</h1>
<p class="lede">Audio plays sound clips on the machine's output device, several at once, driven by components
on entities.</p>

<h2>The concept</h2>
<p>A game needs many sounds playing concurrently, each with its own volume and looping, without allocating while
the game runs. Engines open one output device, keep a bounded pool of <em>streams</em> bound to it, and feed decoded
clip data into those streams.</p>

<h3>Decoded sound</h3>
<p>Audio on a computer is a long run of numbers, <em>samples</em>, played at a fixed rate (for example 44,100 per second).
A clip is decoded once into that raw form; playing it means copying samples to the device just ahead of the speaker. If the
copying is late the sound crackles, which is why audio must never wait on slow work such as loading a file.</p>
<h3>Mixing</h3>
<p>Speakers receive one signal, so several sounds are <em>mixed</em> by adding their samples together, each scaled by its
own volume (<em>gain</em>). Too many loud sounds at once can exceed the maximum and distort, so engines cap the number of
simultaneous voices; a bounded pool also keeps memory use predictable.</p>
<h3>Sound as game state</h3>
<p>Treating a sound as something an entity <em>has</em> (play, stop, loop) rather than a one-off call means it can be saved
in a scene, edited in a tool and driven by the same systems as everything else. The system, not gameplay code, owns the
details of starting and stopping streams.</p>

<h2>How ASGE does it</h2>
""" + AUDIO_DIAGRAM + """
<h3>AudioDevice and AudioStream</h3>
<p><code>asge::audio::AudioDevice</code> owns SDL's audio subsystem, one physical playback device and a fixed pool
of <strong>32</strong> <code>AudioStream</code>s. <code>Initialize()</code> opens the default device;
<code>CreateStream(AudioClip&amp;)</code> returns a <code>std::shared_ptr&lt;AudioStream&gt;</code> matching the clip's
format, and <code>DetachStream()</code> gives the slot back. <code>SetGain()</code> sets the device volume. An
<code>AudioStream</code> wraps one <code>SDL_AudioStream</code>: <code>PutData()</code> queues a clip,
<code>ClearData()</code> empties it, <code>SetAudioGain()</code> sets its own volume. The shared pointer stays valid
even if another detach relocates its slot.</p>
<p><code>Application</code> initializes the device alongside the video system and passes it into your game.</p>

<h3>AudioSource and AudioSystem</h3>
<p>Gameplay does not touch streams. An entity gets an <code>AudioSource</code> component (clip path, volume, loop),
and you use <code>PlayAudioSource</code>, <code>StopAudioSource</code> and <code>DetachAudioSource</code> to change
its state. <code>AudioSystem</code>, the last system in <code>Game::Update</code>'s fixed order (see
<a href="game-loop.html">Game loop &amp; timing</a>), starts newly playing sources, restarts looping ones whose queued audio ran out, stops finished
non-looping ones, and clears the data of stopped ones. A source keeps the same stream for its whole lifetime, so replaying
it never creates a new one. Clips are loaded through the
<a href="assets.html">asset manager</a> as <code>media::AudioClip</code>.</p>
""" + code_card("audio.cpp", "cpp", """using namespace asge::game::components;

auto source = registry.GetComponent<AudioSource>( entity );   // Result<reference_wrapper<AudioSource>>
if ( source )
{
    PlayAudioSource( source.Value().get(), /* inLoop */ true );   // AudioSystem picks it up this frame
    // StopAudioSource( ... ) stops it; DetachAudioSource( device, ... ) frees its pool slot
}""") + """
<h2>See also</h2>
<p>Source: """ + src("Audio/AudioDevice.hpp") + ", " + src("Game/Components/AudioSource.hpp") + ", " + src("Game/Systems/AudioSystem.hpp") + """.
<a href="../../examples/audio_demo.html">Audio demo</a></p>
"""

FILESYSTEM = """
<h1>Filesystem &amp; VFS</h1>
<p class="lede">Assets are referred to by <em>virtual</em> paths, so a game's data does not depend on where it is
installed.</p>

<h2>The concept</h2>
<p>Hard-coding <code>C:\\Users\\me\\game\\hero.png</code> breaks the moment the game moves. A virtual file system maps
short, stable names (<code>textures/hero.png</code>) onto real directories chosen at startup. The same game data then
works from a dev checkout, an installed build or an archive, and tools can remap folders without touching scenes.</p>

<h3>Mounts</h3>
<p>The usual model is the <em>mount</em>: a virtual root such as <code>textures</code> is bound to a real folder. Looking up
a virtual path replaces the root with the real folder, so only the mount table needs to know where data really lives. With
several mounts you can layer a mod folder over the base game, as the first match wins.</p>
<h3>Why not relative paths?</h3>
<p>Relative paths depend on the <em>working directory</em>, which changes with how the game is launched (double click,
terminal, IDE). Absolute paths bake in a developer's machine. Virtual paths avoid both and also use forward slashes
everywhere, so scene files behave the same on Windows, Linux and macOS.</p>
<h3>Watching files</h3>
<p>Tools want to react when a file changes on disk, for example reloading a texture after an artist saves it. Operating
systems offer native notifications for this, which are cheaper and faster than re-scanning folders. The watcher runs on its
own thread so waiting for changes never blocks the game.</p>

<h2>How ASGE does it</h2>
<h3>VirtualFileSystem</h3>
<p><code>asge::filesystem::VirtualFileSystem</code> keeps a list of <em>mounts</em>, each binding a virtual root to a
real directory:</p>
<ul>
  <li><code>Mount(root, realPath)</code> and <code>Unmount()</code> manage bindings; a root can be mounted more than once.</li>
  <li><code>Resolve(virtualPath)</code> returns the real <code>Path</code>, trying each mount whose root prefixes the path in registration order.</li>
  <li><code>Exists()</code>, <code>IsMounted()</code>, <code>ListMounts()</code> and <code>SplitRoot()</code> inspect state.</li>
  <li><code>ToVirtualPath(realPath)</code> goes the other way, which the editor uses when you pick a file on disk.</li>
</ul>
<p>Paths are normalized before use, and fallible calls return <code>Result</code>/<code>BoolResult</code> instead of
throwing.</p>
""" + code_card("vfs.cpp", "cpp", """asge::filesystem::VirtualFileSystem vfs;
vfs.Mount( "textures", "assets/textures" );          // BoolResult

auto real = vfs.Resolve( "textures/hero.png" );      // Result<Path>: assets/textures/hero.png
bool ok   = vfs.Exists( "textures/hero.png" );""") + """
<h3>File IO and watching</h3>
<p>The <code>filesystem</code> namespace also provides <code>ReadText</code>, <code>WriteText</code>,
<code>ReadBinary</code> and <code>Copy</code>, plus file metadata. <code>FileWatcher</code> runs on its own
<code>concurrent::Thread</code> and reports <code>FileEvent</code>s (created, deleted, modified, moved) to an
<code>IFileEventHandler</code>, with a native implementation per platform.</p>

<h2>See also</h2>
<p>Source: """ + src("Core/Filesystem/VirtualFileSystem.hpp") + ", " + src("Core/Filesystem/FileWatcher.hpp") + ", " + src("Core/Filesystem/FileIO.hpp") + """.
<a href="../../examples/file_watching.html">File watching example</a> &middot; <a href="assets.html">Assets</a></p>
"""

ASSETS = """
<h1>Assets</h1>
<p class="lede">Loading an image or a sound is slow; loading it twice is wasteful. An asset layer loads each file once
and shares it.</p>

<h2>The concept</h2>
<p>Assets (textures, fonts, audio, animation data) are loaded by <em>name</em> and cached, so the second request for
the same asset is a lookup. Components then hold a cheap reference or a path instead of a copy, and a scene file can
store just the path.</p>

<h3>Caching and sharing</h3>
<p>If a hundred enemies use the same sprite sheet, loading it a hundred times wastes time and memory. A cache keyed by path
returns the same loaded asset to everyone. Shared ownership means the asset stays alive while anything uses it and can be
freed once nothing does.</p>
<h3>Handles instead of data</h3>
<p>Components that store the loaded data itself cannot be saved to a file, and are expensive to copy. Storing the path (or a
small handle) keeps components light and saveable; a separate step later turns the path into the live resource. That
resolve step is where a missing or broken file is detected and reported.</p>
<h3>Loading cost</h3>
<p>Decoding an image or sound, then uploading it to the GPU, can take milliseconds, enough to drop frames. Engines load at
well-chosen moments (between levels, behind a loading screen) or in the background. Parameters that change the result, such
as a font's pixel size, must be part of the cache key, since the same file at two sizes is two different assets.</p>

<h2>How ASGE does it</h2>
""" + ASSETS_DIAGRAM + """
<h3>AssetManager and AssetPool</h3>
<p><code>asset::AssetManager</code> is the one entry point. It is built over a
<a href="filesystem.html">VirtualFileSystem</a> and owns a path-keyed <code>AssetPool</code> per asset type, each a cache of
<code>std::shared_ptr&lt;Asset&lt;T&gt;&gt;</code>:</p>
<ul>
  <li><code>GetImage</code>, <code>GetAudio</code>, <code>GetFrameTable</code> by virtual path; <code>GetFont</code> by path <em>and</em> pixel height, since a font is baked at a size.</li>
  <li><code>GetTexture</code> uploads an image to the GPU once, caches the <code>ITexture</code> by virtual path and keeps ownership; <code>UnloadTexture</code> drops it.</li>
  <li>Loads fail with a <code>Result</code> error when the path does not resolve through the VFS or the file cannot be decoded.</li>
</ul>
""" + code_card("assets.cpp", "cpp", """asge::game::asset::AssetManager assets( vfs );

auto image = assets.GetImage( "textures/hero.png" );   // Result<shared_ptr<Asset<Image>>>
auto again = assets.GetImage( "textures/hero.png" );   // cached: same asset, no second decode""") + """
<h3>Resolving components</h3>
<p>A <code>Sprite</code> stores its <code>m_VirtualPath</code> and <code>m_SourceRect</code>; those are what round-trip
through a scene file. Each frame <code>ResolveAssets</code> (called from <code>Game::Render</code>) turns the paths of
sprites and animation clip sets back into live textures. A sprite's texture therefore points into the manager's cache and must
not outlive it.</p>

<h3>Spritesheets and animation clips</h3>
<p>A <code>FrameTable</code> is a named sequence of source rects into a spritesheet, loaded from a small TOML file.
A <code>GridSpec</code> describes a contiguous range of cells over a regular grid (row-major or column-major), and
<code>MakeGridFrames</code> does the grid math. An optional <code>frame_durations</code> array gives frames their own
display time. How frame tables are played is covered on the <a href="animation.html">Animation</a> page.</p>

<h2>See also</h2>
<p>Source: """ + src("Game/Assets/AssetManager.hpp") + ", " + src("Game/Assets/AssetPool.hpp") + ", " + src("Game/Assets/FrameTable.hpp") + """.
<a href="../../examples/texture_demo.html">Texture demo</a> &middot; <a href="../../examples/animator_demo.html">Animator demo</a></p>
"""

SCENES = """
<h1>Scenes</h1>
<p class="lede">A scene is one level's worth of entities, saved to a file and loaded back.</p>

<h2>The concept</h2>
<p>Because an ECS world is just entities and plain-data components, a level can be serialized by writing out every
entity's components and rebuilt by reading them back. That makes levels data rather than code, and lets tools such as
the <a href="../../editor/index.html">level editor</a> author them. A scene manager decides which scene is active and how
to switch between them.</p>

<h3>What a scene contains</h3>
<p>A scene stores <em>what is needed to rebuild the world</em>: entities and the plain data of their components, with
references to other things (assets, parent entities) written as stable names instead of memory addresses. Runtime-only state,
such as a loaded texture, is not saved but rebuilt on load from those names.</p>
<h3>Identity across save and load</h3>
<p>Entity ids are only meaningful inside one running program. When a scene is loaded, new entities get new ids, so anything
that refers to another entity (a parent link, say) must be translated from the saved reference to the new one. Getting this
remapping right is the hardest part of any serializer.</p>
<h3>Switching scenes</h3>
<p>Switching can mean destroying the old world and loading the new from disk, which is simple but slow, or keeping visited
scenes in memory so returning is instant at the cost of RAM. Which is right depends on how big levels are and how often
players move between them.</p>

<h3>Layering scenes</h3>
<p>Some content does not replace the level but sits on top of it: a heads-up display, a minimap, a pause menu, a dialog.
Loading such a scene <em>additively</em> keeps the current one alive and adds the new entities next to it, so the two
share one world and one frame. The questions are then who owns the extra scene (whoever loads it must also unload it),
what happens to it when the main scene changes, and whether the scene underneath keeps running while it is shown.</p>

<h2>How ASGE does it</h2>
""" + SCENES_DIAGRAM + """
<h3>SceneSerializer</h3>
<p><code>SceneSerializer</code> writes every alive entity of a <code>Registry</code> to a TOML scene file
(<code>.asgescene</code>) and populates a registry from one. Most component types save themselves: reflect the fields and
the serializer walks them. A component whose file layout reflection cannot describe has its own
<code>Serializer&lt;T&gt;</code> specialization instead. Asset references are stored as virtual paths, which is why scenes
survive being moved: see <a href="filesystem.html">Filesystem &amp; VFS</a>.</p>

<h3>Saving a component</h3>
<p>Reflect a component with <code>ASGE_REFLECT</code>, list it in <code>SerializableComponents</code>, and it is written to
and read from a scene file with no serializer of its own. A field left out of the list is runtime state and is not saved.
The component is stored in a table named after its type. Reading starts from a default-constructed component, so a key
missing from the file keeps the field's default value, and an old scene still loads after you add a field.</p>
""" + code_card("component.hpp", "cpp", """struct Health
{
    int          m_Max    { 100 };           // saved
    float        m_Regen  { 1.0f };          // saved
    asge::graphics::RGBA_Color m_Bar {};     // saved, as one packed integer
    float        m_Shown  { 100.0f };        // runtime only: not in the list below
};

ASGE_REFLECT( Health, &T::m_Max, &T::m_Regen, &T::m_Bar );""") + """
<p>The walk saves these field types:</p>
<ul>
  <li><code>bool</code>, integers, <code>float</code>, <code>double</code> and <code>std::string</code>.
  An integer outside the field's range is ignored on read.</li>
  <li><code>Float2</code>, as two numbers under <code>&lt;key&gt;X</code> and <code>&lt;key&gt;Y</code>, and a colour, as one
  packed integer.</li>
  <li>An enum reflected with <code>ASGE_REFLECT_ENUM</code>, under the name you gave each value. A name that is unknown, or
  missing from the file, keeps the default. Name every value, because one without a name is not written.</li>
  <li>A reflected struct, as a subtable. A <code>std::optional</code> of one is a subtable that exists only while it holds a
  value.</li>
  <li>A list: a <code>std::vector</code> of numbers or strings is a TOML array, a list of <code>Float2</code> is two parallel
  arrays, and a list of reflected structs is an array of tables. An empty list keeps the default.</li>
</ul>
<p>A field that is none of these does not compile, which is the cue to write a <code>Serializer&lt;T&gt;</code> by hand.
Field attributes adjust the file, and a component may define <code>AfterLoad()</code> to fix up derived state after a
read:</p>
<ul>
  <li><code>scene::Key{ "name" }</code> stores the field under another key, so a renamed member keeps reading old files.</li>
  <li><code>scene::Transient{}</code> keeps a field reflected, for tools, but never saves it.</li>
  <li><code>scene::Inline{}</code> writes a nested struct's fields into the parent table, and
  <code>scene::AsNumber{}</code> stores an enum as its number.</li>
</ul>

<h3>Prefabs</h3>
<p>A prefab is a saved entity, with its children, that can be spawned many times. It is an ordinary scene file with exactly
one root entity, written first as Id 0. <code>SceneSerializer::SavePrefab(registry, root, path)</code> saves a root and its
descendants, dropping any link to a parent outside that subtree. <code>AssetManager::GetScenePrefab(virtualPath)</code> loads
and validates the file once and caches the parsed TOML, so spawning many copies does not re-read it.
<code>SceneSerializer::Instantiate(registry, prefab, transform)</code> creates a fresh copy and returns its root. Each copy is
independent, so editing the prefab later does not change existing instances. The optional <code>Transform</code> replaces
the root's. In the editor: <a href="../../editor/work-with-prefabs.html">Work with prefabs</a>.</p>
""" + code_card("prefabs.cpp", "cpp", """auto prefab = assets.GetScenePrefab( "prefabs/enemy.toml" );   // Result, cached by path
auto enemy  = serializer.Instantiate( registry, prefab.Value()->Get(), spawnTransform );  // Result<Entity>""") + """

<h3>SceneManager</h3>
<p><code>SceneManager</code> owns one <code>Registry</code> holding only the <em>active</em> scene's entities.
<code>LoadScene(virtualPath)</code> makes a scene active, <code>SaveScene(path)</code> saves the active one,
<code>UnloadScene()</code> clears it and <code>RenameActiveScene()</code> retags it for "Save As". Every other visited scene
stays resident as an in-memory <em>snapshot</em>, so switching back is instant and does not re-read the file;
<code>EvictCachedScene()</code> and <code>ClearCache()</code> drop snapshots. Entity handles change when a snapshot is
restored, which <code>TakeRestoredEntities()</code> reports as an old-to-new map.</p>
""" + code_card("scenes.cpp", "cpp", """asge::game::scene::SceneManager scenes( vfs );

scenes.LoadScene( "scenes/level1.asgescene" );          // BoolResult
asge::ecs::Registry& registry = scenes.GetRegistry();   // the active scene's entities""") + """
<p><code>Game</code> owns a scene manager and exposes loading through the project API, so a typical game loads a project
and scene instead of building one by hand.</p>

<h3>Additive scenes</h3>
<p><code>LoadSceneAdditive(virtualPath)</code> (or <code>LoadSceneAdditiveFromFile(path)</code> for a real path) loads a
scene <em>next to</em> the active one, which stays active. Its entities live in the same <code>Registry</code>, each tagged
with the scene's <code>SceneId</code>, so <code>EntitiesInScene(id)</code> finds them again. Additive scenes are never
suspended into a snapshot: they survive <code>LoadScene()</code> switching the active scene, and
<code>UnloadAdditiveScene(id)</code> destroys their entities outright. <code>AdditiveScenes()</code> lists what is loaded.
Only the active scene is saved, edited or targeted by <code>ActiveEntities()</code>, and links between entities of
different scenes are unsupported. Asking <code>LoadScene()</code> for a scene that is currently additive fails with
<code>SceneError::SceneLoadedAdditively</code>. <code>RequestLoadAdditive()</code> and <code>RequestUnloadAdditive()</code>
queue a change for the next <code>ApplyPendingTransition()</code>, and <code>Game::LoadSceneAdditive()</code> also resolves
the new scene's assets.</p>
""" + code_card("additive.cpp", "cpp", """scenes.LoadScene( "scenes/level1.asgescene" );          // the active scene
scenes.LoadSceneAdditive( "scenes/hud.asgescene" );     // shown over it, same Registry

scenes.LoadScene( "scenes/level2.asgescene" );          // hud stays; level1 becomes a snapshot
scenes.UnloadAdditiveScene( "scenes/hud.asgescene" );   // entities destroyed, no snapshot""") + """
<p>An additive scene is how ASGE builds a pause menu. A state that returns <code>true</code> from <code>PausesBelow()</code>
and names its own scene in <code>SceneId()</code> makes <code>Game</code> skip every other scene's entities in the
gameplay systems (movement, gravity, path following, collision, audio, animation) while it is on the stack; UI and
rendering keep running. Together with <code>RendersBelow()</code> (draw over the screen underneath) and the default
<code>BlocksUpdateBelow()</code> (the screen's own <code>Update()</code> stops) this freezes the level and leaves the pause
menu live. See <a href="game-loop.html">Game loop &amp; timing</a> for how states stack.</p>

<h2>See also</h2>
<p>Source: """ + src("Game/Scene/SceneManager.hpp") + ", " + src("Game/Scene/SceneSerializer.hpp") + """.
<a href="../../examples/scene_demo.html">Scene demo</a> &middot; <a href="game-loop.html">Game loop &amp; timing</a> &middot;
<a href="ecs.html">ECS</a></p>
"""

PHYSICS = """
<h1>Physics</h1>
<p class="lede">2D physics here means three things: moving things, noticing when they overlap, and deciding what
happens next.</p>

<h2>The concept</h2>
<p>A simple engine splits collision into a <em>broad</em> step (which pairs might touch), a <em>narrow</em> step
(do these two shapes overlap, and by how much) and <em>resolution</em> (push them apart, or just report it). Shapes carry
a <em>layer</em> and a <em>mask</em> so, for example, bullets can ignore other bullets.</p>

<h3>Why a broad phase</h3>
<p>Testing every shape against every other costs O(n&sup2;) checks per frame: 1,000 colliders is about half a million
pairs, almost all of them far apart. The broad phase throws away the obvious non-pairs cheaply, using only bounding
boxes, so the expensive narrow-phase test runs on a handful of candidates.</p>

<h3>Quadtrees</h3>
<p>A <em>quadtree</em> is a tree that recursively splits 2D space. The root covers the whole world; when a node holds
too many elements it is cut into four equal quadrants (NW, NE, SW, SE) and its elements move down into the child that
contains them. Nodes in crowded areas keep splitting, empty areas stay as big cheap nodes. An element that straddles a
split line fits no single quadrant, so it stays in the parent.</p>
<p>Two things follow. A <em>query</em> ("what overlaps this rect?") skips every subtree whose quadrant does not touch
the rect, so it costs roughly O(log n + k) for k results instead of O(n). And a <em>pair search</em> only has to compare
an element with the others in its own node and in the nodes above and below it, never with distant quadrants. The price
is rebuilding the tree when things move; for a moving scene the usual choice is to rebuild it every frame, which is cheap
because inserts are cheap.</p>

<h2>How ASGE does it</h2>
<h3>Components</h3>
<ul>
  <li><code>Velocity</code> and <code>Transform</code>: position changes by velocity each frame.</li>
  <li><code>Collider</code>: a <code>Rect</code> or <code>Circle</code> hitbox, independent of the sprite, with a <code>m_Resolution</code> of <code>Solid</code> (default, pushed out), <code>Trigger</code> (sensor, fires events, never pushed) or <code>Unknown</code> (ignored), plus <code>m_Layer</code> and <code>m_Mask</code> bitmasks. Two colliders only interact if each one's layer is in the other's mask.</li>
  <li><code>Rigidbody</code>: marks an entity as physics-driven (gravity and push-out); an entity needs both <code>Velocity</code> and <code>Rigidbody</code> to be movable, otherwise it acts as static level geometry.</li>
</ul>

<h3>Systems</h3>
<p>These run inside <code>Game::Update</code> in this order (see <a href="game-loop.html">Game loop &amp; timing</a>):</p>
<ol>
  <li><code>GravitySystem</code> and <code>MovementSystem</code>: plain Euler integration, <code>position += velocity * dt</code>.</li>
  <li><code>CollisionSystem</code>: detection, resolution and trigger events in one pass, described below.</li>
</ol>

<h3>Collision pipeline</h3>
""" + PHYSICS_DIAGRAM + """
<ol>
  <li><strong>Build the broad phase.</strong> Every frame, <code>CollisionSystem</code> computes the rect enclosing all colliders, <code>Reset</code>s a <code>spatial::QuadTree&lt;Entity&gt;</code> to that area and <code>Insert</code>s each entity with its world-space bounds. A circle is inserted as its bounding rect, so the tree only ever deals in rectangles.</li>
  <li><strong>Find candidate pairs.</strong> <code>QuadTree::ForEachPair</code> reports each unordered pair of overlapping bounding rects exactly once, never an element with itself.</li>
  <li><strong>Narrow phase, per pair.</strong> Pairs whose layer/mask do not match, with an <code>Unknown</code> resolution, or on the same body are skipped. The rest go through the exact shape test, <code>math::PenetrationVector</code> (rect/rect, circle/circle or rect/circle), which returns a push-out vector or nothing. <code>Solid</code> pairs are pushed apart (mass-weighted; only bodies with <code>Velocity</code> and <code>Rigidbody</code> move). <code>Trigger</code> pairs are recorded instead.</li>
  <li><strong>Emit trigger events.</strong> Only after the traversal ends, so handlers cannot touch the registry mid-walk, <code>OnCollisionTriggerEnter</code> and <code>Stay</code> fire, then <code>Exit</code> for last frame's pairs that are gone, using <code>PhysicsState</code> to remember them.</li>
</ol>

<h3>The QuadTree</h3>
<p><code>asge::spatial::QuadTree&lt;T&gt;</code> (in <code>Core/Spatial</code>) is a region quadtree over axis-aligned rectangles. A leaf splits when it holds more than 16 elements (<code>s_MaxNofElements</code>), down to a depth of 10 (<code>s_MaxDepth</code>). Each element lives in the deepest node whose quadrant fully contains it. Nodes and element blocks are carved out of a fixed-size arena, so <code>Insert</code> never touches the heap; if the arena or element budget runs out the tree degrades (the system logs a warning) instead of failing. Elements cannot be removed one by one, which is why the physics system rebuilds the tree each frame.</p>
<p>Besides <code>ForEachPair</code> it offers <code>Query</code> by rect, point or circle, and <code>Nearest</code> for the closest element to a point.</p>
""" + code_card("physics.cpp", "cpp", """using namespace asge::game::components;

auto& collider = registry.GetOrAddComponent<Collider>( entity ).get();
collider.m_Resolution = ResolutionType::Trigger;   // sensor: reports overlaps, never pushes
collider.m_Layer      = 0b01;                      // I live on layer 1...
collider.m_Mask       = 0b10;                      // ...and only care about layer 2""") + """
<h2>See also</h2>
<p>Source: """ + src("Game/Systems/PhysicsSystem.hpp") + ", " + src("Game/Components/Collider.hpp") + ", " + src("Core/Math/Geometry/Collision.hpp") + ", " + src("Core/Spatial/QuadTree.hpp") + """.
<a href="../../examples/physics_demo.html">Physics demo</a> &middot; <a href="math.html">Math</a></p>
"""

UI = """
<h1>UI</h1>
<p class="lede">Menus and HUDs in ASGE are ordinary entities with UI components, laid out and clicked by two systems.</p>

<h2>The concept</h2>
<p>Game UI has two jobs besides drawing: <em>interaction</em> (is the pointer over this, was it clicked) and
<em>layout</em> (where does each widget go, so you do not position everything by hand). Treating widgets as entities means
the same scene format, hierarchy and editor tooling cover UI too.</p>

<h3>Immediate versus retained UI</h3>
<p>In <em>immediate-mode</em> UI, code describes the interface every frame (<code>if (Button("Play")) ...</code>) and
nothing persists. In <em>retained-mode</em> UI, widgets are objects that exist between frames, hold their own state (hovered,
pressed, value) and can be saved. Game menus and HUDs, which are designed by people and loaded from files, fit retained mode.</p>
<h3>Hit testing and input states</h3>
<p>A button needs more than "mouse is over it". It has states: <em>hovered</em>, <em>held</em> and <em>clicked</em>. A click is
conventionally registered when the button is released <em>while still over the widget</em>, so the player can cancel by
dragging away. Overlapping widgets need a rule for which one receives the click.</p>
<h3>Layout</h3>
<p>Positioning every widget by pixel breaks when the window size or text changes. Layout containers place their children:
a stack lines them up in a row or column, a grid arranges rows and columns, and absolute layout leaves positions alone.
Children can ask to fill the available space or align to an edge. HUD elements are usually anchored to the screen rather
than the world, so they stay put when the camera moves.</p>

<h2>How ASGE does it</h2>
<h3>Widgets</h3>
<p>Each widget is a bundle of components over a <code>UIRect</code>: <code>UIButton</code>, <code>UILabel</code>,
<code>UICheckbox</code>, <code>UISlider</code>, <code>UIProgressBar</code> and <code>UIPanel</code>. You do not assemble these by hand; the
<code>asge::game::ui::Create*</code> functions take a descriptor and return a <code>Result&lt;ecs::Entity&gt;</code>:
<code>CreateLabel</code>, <code>CreateButton</code>, <code>CreateCheckbox</code>, <code>CreateSlider</code>,
<code>CreateProgressBar</code> and <code>CreatePanel</code>. The editor uses the same functions, so what it builds is what a game gets.</p>
""" + code_card("ui.cpp", "cpp", """asge::game::ui::ButtonDesc desc;
desc.m_Name     = "Play";
desc.m_Position = asge::math::Float2{ 16.0f, 16.0f };
desc.m_OnClick  = [] { /* start the game */ };

auto button = asge::game::ui::CreateButton( registry, desc );   // Result<ecs::Entity>""") + """
<h3>Interaction and layout</h3>
<ul>
  <li><code>UIInteractionSystem</code> runs first in a frame (before game logic) and updates every interactable's hovered, held and clicked flags from the <a href="input.html">input state</a>; a button's <code>m_OnClick</code> fires when it is released while hovered.</li>
  <li><code>UILayoutSystem</code> places each panel's children. A panel's layout is <code>Absolute</code> (children keep their position), <code>Grid</code> (rows and columns), <code>VStack</code> or <code>HStack</code>; a child may carry a <code>UILayoutItem</code> to choose whether it fills its slot and how it aligns.</li>
  <li>Widgets are children of panels through the normal entity <code>Hierarchy</code>; a screen-space flag keeps HUD elements fixed while the camera moves.</li>
</ul>
<h3>Sprites and per-state looks</h3>
<ul>
  <li>A <code>Sprite</code> on a widget replaces only its background: it is drawn into the widget's <code>UIRect</code> (a panel insets it by its margin), while label text, a check mark, a slider's filled part and thumb, a progress bar's fill and borders still draw over it. Turn on a sprite's nine-slice margins and the background stretches to any size with its corners intact.</li>
  <li>Add a <code>UIStateAppearance</code> to a button or checkbox to change that look with the state. <code>UIStateSystem</code> picks the state from the <code>Interactable</code> (disabled, pressed, hover, else normal) and applies the matching <code>UIStateLook</code>: a different texture file, a crop of one shared sheet, a tint, a text colour or a text offset. A state without a look shows the base. A checkbox has a second set of looks for while it is checked.</li>
</ul>
""" + code_card("button.toml", "toml", """# tables of the button entity
[UIStateAppearance.Hover]
m_VirtualPath = "/ui/button_hover.png"

[UIStateAppearance.Pressed]
m_VirtualPath = "/ui/button_pressed.png"
m_TextOffsetX = 0.0
m_TextOffsetY = 1.0""") + """
<h3>Progress bars and the debug overlay</h3>
<ul>
  <li><code>UIProgressBar</code> fills between <code>m_Min</code> and <code>m_Max</code> in a <code>FillDirection</code>. Call <code>Step(bar)</code> (or <code>Step(bar, amount)</code>) to advance it: the value is clamped, <code>m_OnValueChange</code> fires with the new value, and <code>m_OnMaxReached</code> fires once it is full.</li>
  <li><code>CreateDebugOverlay</code> makes a label that shows min/avg/max FPS and the entity count on one line. <code>UIDebugOverlaySystem</code> refreshes it every <code>m_RefreshInterval</code> seconds (0.25 by default) from unscaled time, so pausing the game does not freeze it. It is runtime-only and never saved to a scene.</li>
</ul>
<p>Text uses a baked <code>Font</code> loaded through the <a href="assets.html">asset manager</a>; a label with text but no
font path is rejected with <code>UIWidgetError::TextWithNoFont</code>.</p>

<h2>See also</h2>
<p>Source: """ + src("Game/UI.hpp") + ", " + src("Game/Systems/UISystem.hpp") + ", " + src("Game/Components/UI/UIPanel.hpp") + ", " + src("Game/Components/UI/UIProgressBar.hpp") + """.
<a href="../../editor/arrange-the-ui.html">Arrange the UI in the editor</a></p>
"""

MATH = """
<h1>Math</h1>
<p class="lede">The small maths toolbox the rest of the engine leans on: vectors, shapes, collision tests and
interpolation.</p>

<h2>The concept</h2>
<p>2D games are mostly vectors and rectangles. Keeping them in one dependency-free module, rather than reaching into SDL
types, means gameplay, physics, rendering and the editor all speak the same small set of types.</p>

<h3>Vectors</h3>
<p>A 2D vector is a pair of numbers that can mean a position, a direction or a displacement. Adding vectors moves things, a
scalar multiple stretches them, and its length gives distance or speed. Working with vectors instead of separate x and y
variables keeps formulas short and hard to get wrong.</p>
<h3>Shapes and overlap tests</h3>
<p>Two axis-aligned rectangles overlap exactly when they overlap on both axes, which costs a handful of comparisons. Two
circles overlap when the distance between their centres is smaller than the sum of the radii. Cheap tests like these are why
games approximate complicated art with simple collision shapes.</p>
<h3>Penetration</h3>
<p>Knowing that two shapes overlap is not enough to react; you also need to know how to separate them. The
<em>minimum translation vector</em> is the shortest move that makes them just touch. For rectangles it is the smaller of the
overlaps on the two axes; for circles it lies along the line between the centres.</p>
<h3>Interpolation and easing</h3>
<p>Interpolating means blending between two values by a fraction <code>t</code> from 0 to 1. Feeding <code>t</code> through
an <em>easing</em> function makes motion start slowly, end softly or overshoot, which is what makes UI and animation feel
natural. Splines extend this idea to smooth curves through several points. Floating-point rounding means tests on values
should allow a small tolerance instead of exact equality.</p>

<h2>How ASGE does it</h2>
<h3>Linear algebra</h3>
<p><code>asge::math::Vec2&lt;T&gt;</code> (and <code>Vec3</code>), built on a shared <code>VecN</code>, with the common
aliases <code>Float2</code>, <code>Double2</code>, <code>Int2</code> and <code>Int642</code>. Arithmetic operators are
provided; positions, sizes and mouse deltas throughout the API are <code>Float2</code> or <code>Int2</code>.</p>

<h3>Geometry and collision</h3>
<p><code>Rect</code> and <code>Circle</code> are the two collider shapes. <code>Collision.hpp</code> has the overlap tests
(<code>AabbOverlap</code>, <code>CircleOverlap</code>) and <code>PenetrationVector</code> overloads for every
rect/circle pairing, returning an <code>std::optional&lt;Float2&gt;</code> that says how to push the first shape out of the
second. <a href="physics.html">Physics</a> is built on these.</p>

<h3>Interpolation</h3>
<ul>
  <li>Scalar helpers in <code>Scalar.hpp</code>: <code>Clamp</code>, <code>Lerp</code>, <code>Normalize01</code> and <code>Remap</code> (map a value from one range to another).</li>
  <li><code>Easing</code> and <code>Ease(easing, t)</code>: <code>Linear</code>, <code>InQuad</code>, <code>OutQuad</code>, <code>InOutQuad</code>, <code>OutCubic</code>; the input is clamped to [0, 1].</li>
  <li><code>Tween&lt;T&gt;</code>: moves a float, <code>Float2</code> or similar from one value to another over a duration; call <code>Update(dt)</code> each frame and read <code>Value()</code>.</li>
  <li><code>CatmullRomSpline</code>: a smooth curve through waypoints, with arc-length sampling so motion along it is at constant speed. <code>PathFollowingSystem</code> and the editor's path preview use it.</li>
</ul>
""" + code_card("math.cpp", "cpp", """using asge::math::Easing;

asge::math::Tween<float> slide( 0.0f, 100.0f, /* seconds */ 2.0f, Easing::OutQuad );

// each frame:
slide.Update( dt );
float x = slide.Value();       // eased value; slide.IsFinished() once the duration has elapsed""") + """
<h2>See also</h2>
<p>Source: """ + src("Core/Math/Scalar.hpp") + ", " + src("Core/Math/Geometry/Collision.hpp") + ", " + src("Core/Math/Interpolation/Tween.hpp") + """.
<a href="../../examples/rotation_demo.html">Rotation demo</a> &middot; <a href="../../examples/path_following_demo.html">Path following demo</a></p>
"""

QUESTS = '''
<h1>Quests</h1>
<p class="lede">A quest is a task the player can take on, made of stages that advance when gameplay events happen.
The quest system watches events; it never polls the world.</p>

<h2>The concept</h2>
<p>A quest such as "Wolves of the Forest" is a small state machine. It is made of <strong>stages</strong> played in order,
and each stage has <strong>objectives</strong> (kill five wolves, enter the den). When every required objective of the
current stage is done, the quest moves on; a stage marked final completes it. A quest is not a level: one level can hold
many quests and one quest can span levels.</p>

<h3>Definition and progress are separate</h3>
<p>What a quest <em>is</em> (its stages, objectives and texts) never changes while the game runs, so it can be loaded from a
data file. What a quest has <em>done so far</em> (its state, its current stage, one counter per objective) is a small
separate record per quest. Keeping them apart makes saving trivial: a save stores only the records and the definitions are
reloaded from the files.</p>
<h3>Why events, not polling</h3>
<p>The cheap way to track "kill five wolves" is to check a kill counter every frame. It couples the quest code to the combat
code and scales badly. The alternative is for the game to announce what happened ("an enemy of type wolf was killed") and for
the quest system to react only then. State-like goals work the same way: the inventory announces when the herb count
changes, and a timer announces when it runs out.</p>
<h3>Flags, conditions and branching</h3>
<p>Quests rarely run in a straight line. A <strong>flag</strong> is a named true/false value shared by every quest ("spared
the pup"). A <strong>condition</strong> asks a question about the world (a flag, another quest's state, the player's level)
and gates things: whether a quest may start, or which stage follows. Conditions only read state; changing the world is what
<strong>actions</strong> are for.</p>

<h2>How ASGE does it</h2>
<table>
<thead><tr><th>Piece</th><th>Job</th></tr></thead>
<tbody>
<tr><td><code>EventBus</code></td><td>Delivers typed events. It knows nothing about quests (see <a href="events-signals.html">Events &amp; signals</a>).</td></tr>
<tr><td><code>QuestEventRegistry</code></td><td>The vocabulary quest files can use: the events, filter types, actions and conditions the game registered.</td></tr>
<tr><td><code>QuestSetLoader</code></td><td>Reads the XML and checks every name and value against the registry. A failed load leaves the current set untouched.</td></tr>
<tr><td><code>QuestManager</code></td><td>Owns the registry, the loaded quests and their progress. Listens to events and advances stages.</td></tr>
<tr><td><code>FlagStore</code></td><td>The world flags of the loaded set, shared by all its quests.</td></tr>
</tbody>
</table>
<p>None of these are ECS components: they are engine-level objects the game creates once.</p>

''' + QUEST_SETUP_DIAGRAM + '''
<h3>1. Describe the events in C++</h3>
<p>A game event is a plain struct. Reflecting its fields with <code>ASGE_REFLECT</code> is what makes them visible to quest files (the
<a href="../../editor/index.html">editor</a> reads the same reflection): a field <code>m_Target</code> is filtered as <code>target</code>.
Fields of an id type are matched by name through a <code>NameTable</code>.</p>
''' + code_card("quest_setup.cpp", "cpp", '''struct EnemyKilled { EntityTypeId m_Target; };
ASGE_REFLECT( EnemyKilled, &T::m_Target );

struct GiveReward : asge::game::quest::Action {};
ASGE_REFLECT_DERIVED( GiveReward, asge::game::quest::Action );

NameTable<EntityTypeId> entityTypes { { "wolf", { 1 } }, { "bear", { 2 } } };

EventBus bus;
QuestManager quests( vfs, bus );
QuestEventRegistry& registry = quests.Registry();

registry.RegisterNameFilter( entityTypes );
registry.Register<EnemyKilled>( "EnemyKilled" );
registry.RegisterAction<GiveReward>(
    []( GiveReward const&, QuestContext const& ) { /* give the reward */ } );

quests.LoadQuestSet( "assets/questset.xml" );''') + '''
<h3>2. Write the quests as data</h3>
<p>A <em>quest set</em> file declares the world flags and lists one file per quest. Register events and actions before
loading, because the loader checks the quest files against the registry.</p>
''' + code_card("questset.xml", "xml", '''<QuestSet>
    <Flags>
        <Flag name="spared_pup" />
    </Flags>
    <Quest name="wolves_of_the_forest" path="assets/quest_1.xml" />
    <Quest name="the_hunters_trust"    path="assets/quest_2.xml" />
</QuestSet>''') + code_card("quest_1.xml", "xml", '''<Quest id="wolves_of_the_forest" title="Wolves of the Forest">

  <Stage id="hunt" next="done" initial="true">
    <Description>Kill 5 wolves in the forest.</Description>
    <Objective id="kill_wolves" type="EnemyKilled" target="wolf" count="5"/>
    <Objective id="find_den" type="AreaEntered" target="wolf_den" optional="true"/>
  </Stage>

  <Stage id="done" final="true">
    <Description>The hunter thanks you.</Description>
    <OnEnter>
      <SetFlag name="spared_pup" value="true"/>
      <Action name="GiveReward"/>
    </OnEnter>
  </Stage>

</Quest>''') + '''
<p>In an <code>&lt;Objective&gt;</code>, <code>id</code>, <code>type</code>, <code>count</code> and <code>optional</code> are
reserved; every other attribute is a <em>filter</em> on the event's fields, and the event matches only when all filters
match. An objective with no filters matches every event of its type. A quest can also declare
<code>&lt;Prerequisites&gt;</code> (conditions that must hold to start), <code>&lt;Excludes&gt;</code> (quests it locks when
it starts) and <code>&lt;FailIf&gt;</code> (events that fail it). Conditions are <code>QuestCompleted</code>,
<code>QuestStatus</code>, <code>Flag</code>, <code>Condition</code> (a game-registered check), and the combinators
<code>AllOf</code>, <code>AnyOf</code> and <code>Not</code>. A stage can hold <code>&lt;Transition goto="..."&gt;</code>
elements whose conditions pick the next stage instead of <code>next</code>.</p>

<h3>3. Start quests and emit events</h3>
<p>The game decides when a quest starts; the quest system does not know about levels or NPCs. After that, gameplay code just
emits events.</p>
''' + code_card("play.cpp", "cpp", '''if ( quests.CanStart( "wolves_of_the_forest" ) )
    quests.Start( "wolves_of_the_forest" );

bus.Emit( EnemyKilled{ { 1 } } );   // a wolf: counts toward kill_wolves''') + '''

<h3>Quest states</h3>
<p>Every quest starts <code>Available</code>. <code>Start()</code> makes it <code>Active</code>, and from there it ends
<code>Completed</code> or <code>Failed</code>. A quest is <code>Locked</code> only when another quest's
<code>&lt;Excludes&gt;</code> locked it. Starting a <code>Locked</code> quest fails, and starting one that already ran does
nothing.</p>
''' + QUEST_STATES_DIAGRAM + '''
<h3>What happens when an event is emitted</h3>
<ol>
  <li>Every <em>active</em> quest looks at the event. If it matches one of the quest's <code>FailIf</code> events, the quest
  becomes <code>Failed</code> and goes no further.</li>
  <li>Otherwise each objective of the quest's <em>current</em> stage that the event matches gains one (up to its
  <code>count</code>). Objectives of other stages are never touched.</li>
  <li>If that completes the stage (every non-optional objective is at its count), the next stage is chosen: the first
  <code>Transition</code> whose conditions hold, otherwise <code>next</code>. A final stage completes the quest.</li>
  <li>Only now, once every quest has seen the event, the hooks run: <code>Failed</code> hooks first, then for each advanced
  quest its stage-completed hook, the new stage's <code>OnEnter</code> steps in file order, the stage-entered hook and, for a
  final stage, the quest-completed hook.</li>
</ol>
''' + QUEST_EVENT_DIAGRAM + '''
<p>Running the hooks after the loop is deliberate: an action that emits another event cannot move a quest that has not yet
handled the first one. One event moves a quest forward by at most one stage. Everything happens synchronously inside
<code>Emit</code>; nothing runs per frame.</p>

<h3>Lifecycle hooks</h3>
<p>The manager exposes <code>ConnectOnQuestEntered</code>, <code>ConnectOnQuestStageEntered</code>,
<code>ConnectOnQuestStageCompleted</code>, <code>ConnectOnQuestCompleted</code> and <code>ConnectOnQuestFailed</code>. Each
calls back with a <code>QuestContext</code> holding the quest instance, the stage the hook is about and the flags. The context
refers into the manager, so do not keep it past the call. This is where a game updates its quest log, plays a sound or hands
out a reward.</p>

<h3>Saving progress</h3>
<p><code>SaveProgress()</code> returns an XML node with the flags and each quest's state, current stage and objective
counters; <code>LoadProgress()</code> restores it. Load the quest set first: definitions are not saved. Anything missing from
the save is reset, <code>OnEnter</code> steps and hooks do not run again, and a bad save changes nothing.</p>

<h3>In the editor</h3>
<p>The level editor has a quest panel that edits these same files (<a href="../../editor/design-quests.html">Design quests</a>). It loads the game's module to learn which events, actions
and conditions exist, and checks values by field type with the same rules the loader uses, so most mistakes are caught before
the game runs. Name values (such as <code>target="wolf"</code>) are only fully checked when the game loads the file.</p>

<h3>What it does not do yet</h3>
<ul>
  <li>No <code>&lt;Reward&gt;</code> element and no <code>repeatable</code> attribute: use an <code>&lt;Action&gt;</code> in the
  final stage's <code>OnEnter</code>.</li>
  <li>Prerequisites are checked when a quest is started or asked about with <code>CanStart</code>, not re-checked when another
  quest completes.</li>
  <li>Every flag starts <code>false</code>, and a load resets missing ones to <code>false</code>.</li>
</ul>

<h2>See also</h2>
<p>Source: ''' + src("Game/Design/Quests/QuestManager.hpp") + ", " + src("Game/Design/Quests/QuestEventRegistry.hpp") + ", " + src("Game/Design/Quests/QuestData.hpp") + '''.
<a href="''' + f"{GITHUB_URL}/tree/main/examples/quest_demo" + '''" target="_blank" rel="noopener">Quest demo</a> &middot;
<a href="events-signals.html">Events &amp; signals</a> &middot; <a href="scenes.html">Scenes</a></p>
'''

PAGES = [
    ("input", "Input", "How raw keyboard and mouse events become the questions gameplay code asks, such as whether a key is down, was just pressed or was just released, and how the per-frame input state is kept and queried.", INPUT),
    ("rendering", "Rendering", "The thin rendering layer over SDL3: the VideoSystem and window, the abstract IRenderer, textures and sprites, cameras, and how draw calls reach the backend each frame.", RENDERING),
    ("audio", "Audio", "How ASGE opens the audio device and mixes several clips at once through a pool of streams, and how AudioSource components and the AudioSystem drive playback from the scene.", AUDIO),
    ("filesystem", "Filesystem & VFS", "How virtual paths are mounted onto real directories so game data does not depend on where it lives, plus the file IO helpers and the file watcher used to detect changes on disk.", FILESYSTEM),
    ("assets", "Assets", "How the AssetManager loads each file once and caches it by virtual path, how sprites are resolved into textures, and how spritesheet frame tables describe animation frames.", ASSETS),
    ("animation", "Animation", "How sprite animation is driven by a state machine: flags and triggers set by gameplay code, transitions that pick the clip, how AnimatorSystem advances frames into the Sprite, and directional variants chosen from a heading.", ANIMATION_BODY),
    ("scenes", "Scenes", "How a level's entities are saved to a scene file and loaded back by the SceneSerializer, and how the SceneManager keeps one active scene and caches visited ones for instant switching.", SCENES),
    ("physics", "Physics", "How movement, gravity and collisions work: colliders with layers and masks, a QuadTree broad phase feeding a shape-accurate narrow phase, solid push-out, and trigger enter/stay/exit events.", PHYSICS),
    ("ui", "UI", "How menus and HUDs are built from ordinary entities with UI components, created through the Create* helpers, then laid out and made clickable by the layout and interaction systems.", UI),
    ("quests", "Quests", "How quests are described as stages and objectives in data files, advance from typed gameplay events instead of polling, branch on flags and conditions, report through lifecycle hooks, and save their progress.", QUESTS),
    ("math", "Math", "The maths toolbox the engine leans on: vectors, Rect and Circle shapes, overlap and penetration tests, plus easing curves, tweens and splines for smooth motion.", MATH),
]

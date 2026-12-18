"""Editor section: an overview plus a task-based guide to asge-editor.

Rewritten from the former per-topic pages; screenshots under assets/img/editor/
are reused. Tasks without a screenshot (marked below) ship text-only.
"""
import html

from _shared import GITHUB_URL, Page, code_card, register, render_page

IMG = "../assets/img/editor"


def shot(name: str, alt: str) -> str:
    return f'<img src="{IMG}/{name}" alt="{html.escape(alt)}" loading="lazy"/>'


def kv_table(rows: list[tuple[str, str]], head: tuple[str, str] = ("Item", "What it does")) -> str:
    body = "".join(f"<tr><td>{a}</td><td>{b}</td></tr>" for a, b in rows)
    return f"<table><tr><th>{head[0]}</th><th>{head[1]}</th></tr>{body}</table>"


BUILD_SNIPPET = """cmake --preset windows-editor-debug
cmake --build --preset windows-editor-debug --target asge-editor
# binary lands at bin/Debug/asge-editor.exe"""

# (slug, title, summary, body). Each body starts with an h1.
TASKS = [
    ("create-a-project", "Create a project",
     "Create or open a project and save its scenes from the File menu.",
     f"""
<h1>Create a project</h1>
<p class="lede">A project is the durable unit; a scene is one of its levels. Everything project- and scene-related lives under the File menu.</p>
{shot("file-menu.png", "The File menu with Create a Project and Create a Scene expanded")}
<h2>Steps</h2>
<ol>
  <li>Choose <strong>File &rarr; New &rarr; Create a Project...</strong>.</li>
  <li>Enter a name and a folder, the grid spacing and the game window size.</li>
  <li>Confirm. The editor creates the project and saves an <em>Empty Scene</em> inside it.</li>
</ol>
<p><strong>Result:</strong> an <code>.asgeproject</code> file plus one <code>.asgescene</code>, both open in the editor.</p>
<h2>File menu reference</h2>
{kv_table([
    ("New &rarr; Create a Project...", "Name, folder, grid spacing and game window size; auto-creates and saves an &quot;Empty Scene&quot;."),
    ("New &rarr; Create a Scene...", "Adds a new scene to the current project (disabled without one)."),
    ("Save / <kbd>Ctrl+P</kbd>", "Saves only the project file (mounts, assets, view, scene list) - never scene data, even a dirty scene."),
    ("Save As...", "Copies the project and every scene file to a new folder."),
    ("Save Scene / <kbd>Ctrl+S</kbd>", "Saves the active scene's entities."),
    ("Open... / Open Scene...", "Opens an existing <code>.asgeproject</code> / adds an existing <code>.asgescene</code> to the current project."),
], ("Item", "What it does"))}
<p>Every scene-affecting item is disabled while no project is open, and scene-specific ones stay disabled until a scene is active: there is nowhere for a new entity or asset import to persist to otherwise.</p>
<h2>What is stored where</h2>
<ul>
  <li><code>.asgeproject</code> - VFS mounts, known asset paths, view settings (grid spacing, target game window size) and the list of scene files.</li>
  <li><code>.asgescene</code> - a plain TOML file with one level's entities, the same format <code>SceneManager::SaveScene/LoadScene</code> use anywhere in the engine.</li>
  <li><code>asge.session</code> - remembers which project and scene were active; auto-saved every 30 seconds and restored on the next launch. It lives in your per-user data folder (<code>%APPDATA%\\ASGE\\Editor</code> on Windows), not next to the executable, so it works when the editor is installed somewhere read-only such as <code>C:\\Program Files</code>.</li>
</ul>
<p>Next: <a href="work-with-scenes.html">Work with scenes</a>.</p>
"""),
    ("work-with-scenes", "Work with scenes",
     "Switch between a project's scenes, spot unsaved changes and rename a scene.",
     f"""
<h1>Work with scenes</h1>
<p class="lede">A project can hold many scenes; the editor keeps exactly one active at a time.</p>
{shot("project-scene-hud.png", "The Project and Scene HUD next to the viewport")}
<h2>Steps</h2>
<ol>
  <li>Find the HUD panel next to the viewport's mouse-position readout. It shows <code>Project: &lt;name&gt;</code> and a <strong>Scene</strong> dropdown listing every scene the project knows about.</li>
  <li>Pick another scene. If the current one has unsaved changes (a filled dot next to the dropdown), it is saved first.</li>
  <li>To rename the active scene, use the Scene panel. This moves its <code>.asgescene</code> file on disk to match; no copy is left behind under the old name.</li>
</ol>
<p><strong>Result:</strong> selection, dirty state and asset resolution are reset for the incoming scene.</p>
<h2>How switching works</h2>
<p><code>SceneManager</code> keeps one scene's entities live at a time. Switching away suspends the outgoing scene into an in-memory snapshot instead of destroying it, and switching back to a visited scene restores that snapshot instead of re-reading from disk. Repeat switching is fast and a stale scene's entities never bleed into rendering, picking or the entity list.</p>
<p>Previous: <a href="create-a-project.html">Create a project</a> &middot; Next: <a href="navigate-the-viewport.html">Navigate the viewport</a>.</p>
"""),
    ("navigate-the-viewport", "Navigate the viewport",
     "Move entities, pan, zoom and set up the reference grid.",
     f"""
<h1>Navigate the viewport</h1>
<p class="lede">The viewport is a real, resizable window with the engine's own camera and viewport math underneath, so every overlay pans and zooms exactly like the scene.</p>
{shot("viewport-grid.png", "The viewport with its reference grid")}
{kv_table([
    ("Left-drag", "Move the clicked entity (or drag a gizmo arm to constrain to one axis)."),
    ("Middle-drag", "Pan the camera."),
    ("Scroll", "Zoom, anchored on the point under the cursor."),
    ("Restore View", "Reset pan and zoom to the default."),
], ("Input", "Effect"))}
<h2>Set the grid spacing</h2>
{shot("grid-settings.png", "The Grid settings dialog")}
<ol>
  <li>Open <strong>View &rarr; Grid</strong> (disabled without a project).</li>
  <li>Set the world-space spacing between the reference grid lines drawn behind every sprite.</li>
</ol>
<p>The value is saved in the project's own <code>[View]</code> settings, not in scene data.</p>
<p>Previous: <a href="work-with-scenes.html">Work with scenes</a> &middot; Next: <a href="configure-the-game-window.html">Configure the game window</a>.</p>
"""),
    ("configure-the-game-window", "Configure the game window",
     "Set the target game window size and preview what each camera frames.",
     f"""
<h1>Configure the game window</h1>
<p class="lede">Tell the editor what size a real build of the game runs at, so the previews match.</p>
{shot("game-window-settings.png", "The Game Window settings dialog")}
<h2>Steps</h2>
<ol>
  <li>Open <strong>View &rarr; Game Window</strong> (disabled without a project).</li>
  <li>Set the target width and height. They are saved in the project's <code>[View]</code> settings.</li>
</ol>
<h2>Previews</h2>
<ul>
  <li>Every entity with a <code>Camera</code> component gets a live preview box: a world-space rectangle showing exactly what that camera frames at the configured game window size, centred on the entity's visual midpoint (its sprite's bounds, not just its transform's corner) at that camera's zoom. It uses the same math as <code>systems::CameraSystem</code> at runtime but is never applied to the editor's own view.</li>
  <li>A separate preview anchored at the world origin shows the letterboxed game window itself, regardless of any camera, dimming everything outside it like a real letterbox.</li>
</ul>
<p>Previous: <a href="navigate-the-viewport.html">Navigate the viewport</a> &middot; Next: <a href="add-entities-and-components.html">Add entities and components</a>.</p>
"""),
    ("add-entities-and-components", "Add entities and components",
     "Create entities, edit their components in the Inspector and organise them in a hierarchy.",
     f"""
<h1>Add entities and components</h1>
<p class="lede">Every entity in the active scene is listed on the right; click one, or click it in the viewport, to edit it live in the Inspector.</p>
{shot("add-component.png", "The Inspector's Add Component list")}
<h2>Steps</h2>
<ol>
  <li>Click <strong>Create Entity</strong> in the Entities panel (or <strong>Create UI Element</strong>, see <a href="arrange-the-ui.html">Arrange the UI</a>).</li>
  <li>Select it. The Inspector shows one collapsible section per component the entity has.</li>
  <li>Use <strong>Add Component</strong> to attach more. Edit fields directly: there is no intermediate copy and no Apply step.</li>
  <li>The trailing <strong>x</strong> on a section removes that component. <strong>Duplicate</strong> copies the entity with everything under it into the same parent; <strong>Delete</strong> removes just that entity and its children become roots.</li>
</ol>
<h2>Component types</h2>
<p>A fixed, explicit set rather than generic reflection; each has a hand-written editor next to its <code>Serializer&lt;T&gt;</code>.</p>
{kv_table([
    ("Name / Transform", "Display name; position, rotation, scale."),
    ("Sprite", "Virtual texture path (picked from known assets, not typed), crop with a <strong>Pick...</strong> picker, tint, blend mode and <strong>Nine-slice</strong> margins."),
    ("Collider", "Rect or circle shape, drawable on the viewport: <a href='add-a-collider.html'>Add a collider</a>."),
    ("Camera", "Zoom and follow-smoothing; previewed live in the viewport."),
    ("AudioSource", "Clip path (picked from known audio), volume, loop."),
    ("Animation", "Clip path, frame duration, named clips (<strong>Edit Clips</strong>, see <a href='animate-a-sprite.html'>Animate a sprite</a>) and a Play/Stop button. It starts stopped so nothing auto-plays when added."),
    ("Path", "A route's waypoints, loop flag, <em>Linear</em> checkbox and resolution, authored on the viewport: <a href='follow-a-path.html'>Make an entity follow a path</a>."),
    ("PathFollow", "Speed, H/V offset and align-rotation for an entity that rides its parent's Path."),
    ("Velocity / Rigidbody", "Plain physics data: linear velocity, mass and drag."),
    ("RenderInfo", "Layer, Y-sort, screen space and sort inheritance. Added automatically, once, whenever a Sprite is."),
    ("UI components", "UIRect, UIButton, UILabel, UICheckbox, UISlider, UIProgressBar, UIPanel and UILayoutItem. UIStateAppearance is added from the list: <a href='arrange-the-ui.html'>Arrange the UI</a>."),
], ("Component", "Fields"))}
<h2>Parent entities</h2>
<p>The Entities panel is a tree: roots at the top level, children nested behind a collapsible arrow. A selected child shows a read-only <em>Parent</em> line. A child's transform is relative to its parent, so moving the parent moves everything under it.</p>
{kv_table([
    ("New Child", "Right-click a row: creates a new entity with just a Transform, attached under that row."),
    ("Detach", "Right-click a child row to make it a root again (disabled on a root)."),
    ("Remove", "Right-click a row to destroy the entity and its whole subtree."),
    ("Reparent", "Drag one row onto another to make it that entity's child. Dropping onto itself or its own descendant does nothing."),
], ("Action", "How"))}
<h2>Disable an entity</h2>
<p>The <strong>Disabled</strong> checkbox at the top of the Inspector turns an entity off, along with everything under it. A child disabled only because of its parent shows an <em>(inherited from parent)</em> hint. A closed-eye icon marks a disabled row, and every ancestor of a disabled entity too, so it stays visible when its branch is collapsed. Disabled entities stop drawing collider, camera and waypoint overlays.</p>
<h2>Unsaved changes</h2>
<p>Every field edit, component add/remove, or duplicate/delete marks the scene dirty (the dot next to the Scene selector). Dragging a scalar does not re-resolve assets on each intermediate value, so it stays cheap. Adding a Sprite, or a component with an asset-path field (Animation, AudioSource), resolves it immediately, so a newly picked texture or clip shows up without changing selection.</p>
<p>Previous: <a href="configure-the-game-window.html">Configure the game window</a> &middot; Next: <a href="arrange-the-ui.html">Arrange the UI</a>.</p>
"""),
    ("arrange-the-ui", "Arrange the UI",
     "Create buttons, labels, checkboxes, sliders and panels and let a panel lay them out.",
     f"""
<h1>Arrange the UI</h1>
<p class="lede">Build HUDs and menus without writing TOML. Widgets are assembled through the same <code>ui::Create*</code> functions a game uses, so what you see is what a game gets.</p>
<h2>Create a widget</h2>
<ol>
  <li>Click <strong>Create UI Element</strong> in the Entities panel (disabled until a project is open).</li>
  <li>Pick a type, then fill in its details. <strong>Back</strong> returns to the type list; <strong>Discard</strong> closes without creating.</li>
  <li>In the <strong>Panel Parent</strong> section at the end of every form, choose a panel (default <code>(none)</code>) to create the widget as that panel's child. A panel can parent another panel, which is how you nest layouts.</li>
</ol>
{shot("create-ui-widget.png", "The type list of the Create UI Element dialog")}
{kv_table([
    ("Button", "Name, position, size, enabled flag, Color / Hover / Pressed colours, optional caption."),
    ("Label", "Text, font, size, alignment and colour. Auto Size fits the rect to the text; turn it off for a fixed size."),
    ("Checkbox", "Box colours, the check colour and whether it starts checked."),
    ("Slider", "Min, Max and starting Value, the track colour and the thumb's Color / Hover / Pressed colours."),
    ("Progress Bar", "Fill direction, Min, Max and Start, the default step, and the background, fill and border colours."),
    ("Panel", "Background and border colours, margin, padding, spacing and a layout for its children. Margin and padding are the same on every side until you tick <em>Per side</em> in the Inspector."),
], ("Type", "Settings"))}
<p>Every type also takes a Name, a Position and a <em>Screen Space</em> flag (on by default, so HUD elements stay put while the viewport pans and zooms). Fonts are picked from those known to the asset explorer. Afterwards each widget's components appear as Inspector sections (UIRect, Interactable, UIButton, UILabel, UICheckbox, UISlider, UIProgressBar, UIPanel) without an <strong>x</strong>: delete the whole entity instead. You can also drag an entity's row onto a panel in the Entities tree to move it in later.</p>
<h2>Panel layouts</h2>
<p>A panel's <strong>Layout</strong> decides where its children go, applied live in the viewport. Margin and padding are one value for all four sides until you tick <em>Per side</em>.</p>
{shot("panel-layouts.png", "A UIPanel in the Inspector: per-side padding and the Layout dropdown")}
{kv_table([
    ("Absolute", "Children keep whatever position and size they have."),
    ("Grid (Rows, Columns)", "Equal cells, filled row by row in sibling order."),
    ("VStack (Rows)", "Equal-height rows, each as wide as the panel, top to bottom."),
    ("HStack (Columns)", "Equal-width columns, each as tall as the panel, left to right."),
], ("Layout", "Behaviour"))}
<p>Slots sit inside the panel's rect, inset by its Margin and Padding, with Spacing between neighbours. A child takes the next slot in sibling order (the order in the Entities tree) and only children with a Transform count; children past the last slot keep their own position.</p>
<h2>Per-child options</h2>
<p>By default a child stretches to fill its slot on both axes. Add a <code>UILayoutItem</code> from the Inspector's Add Component list to change that.</p>
{shot("per-child-options.png", "A UILayoutItem section: fill and alignment per axis")}
{kv_table([
    ("Fill X / Fill Y", "Stretch the child to the slot on that axis; off keeps the child's own size."),
    ("Align X / Align Y", "Where a non-filling axis sits in the slot: Start, Center or End."),
], ("Field", "What it does"))}
<p>Auto-sized labels fit their text, so they are never stretched, even with Fill on, but they can be aligned. A sprite on a widget is drawn into the widget's rect, so it follows the slot like the widget does.</p>
<h2>Sprites and states on a widget</h2>
<p>Give a widget a <code>Sprite</code> and it becomes the widget's background; text, check mark, slider thumb and progress fill still draw over it. Tick <strong>Nine-slice</strong> in the Sprite section to keep the borders crisp when the widget is resized. To change the look with the state, add a <code>UIStateAppearance</code> to a button or checkbox from Add Component.</p>
{shot("widget-with-sprite.png", "A button with a cropped, nine-sliced Sprite behind its UIButton and UILabel")}
{shot("ui-state-appearance-component.png", "The UIStateAppearance section with its Preview selector and the four states")}
<ol>
  <li>In the <strong>UIStateAppearance</strong> section, open a state (Normal, Hover, Pressed, Disabled; a checkbox also has the four <em>Checked</em> states) and tick <strong>Override</strong>.</li>
  <li>Choose what the state changes the sprite to: <strong>Texture path</strong> (a separate file per state) or <strong>Source rect (crop)</strong> (one sheet). Only the field for that mode is shown. You can also set a tint, a text colour and a text offset.</li>
  <li>For crops, click <strong>Pick Crops...</strong>. The panel shows the sheet once with every state listed beside it; drag on the sheet to assign the crop to the selected state, and with <em>Auto-advance</em> on it moves to the next state. <strong>Clear crop</strong> goes back to the base look.
    {shot("pick-crops-ui-state.png", "Pick State Crops: one crop per state, each outlined on the sheet")}</li>
  <li>Use the <strong>Preview</strong> selector (Off, Normal, Hover, Pressed, Disabled) to see a state in the viewport without playing the game. The preview is never saved; set it to Off before editing the sprite itself.</li>
</ol>
<p>Crop states are ignored while an Animator drives the sprite's crop, and the section warns you if both are present.</p>
<h2>Good to know</h2>
<ul>
  <li><strong>The layout wins.</strong> A child of a Grid/VStack/HStack panel has its position (and size, unless a UILayoutItem says otherwise) recomputed every frame, so dragging it or editing its Transform won't stick. Edit the panel, or set it to Absolute.</li>
  <li><strong>Duplicate keeps the layout.</strong> Duplicating a child puts the copy in the same panel as its next slot; duplicating a panel copies everything inside it.</li>
  <li><strong>Not interactive here.</strong> The editor only draws UI: buttons, checkboxes and sliders react to clicks only when run in a game. Use a widget's <em>Preview</em> selector to see its states.</li>
  <li><strong>Panels sit behind.</strong> New panels draw on a layer behind ordinary widgets so their contents stay visible.</li>
</ul>
<p>Previous: <a href="add-entities-and-components.html">Add entities and components</a> &middot; Next: <a href="import-and-inspect-assets.html">Import and inspect assets</a>.</p>
"""),
    ("import-and-inspect-assets", "Import and inspect assets",
     "Mount asset folders, load assets and preview them in the Asset Inspector.",
     f"""
<h1>Import and inspect assets</h1>
<p class="lede">Assets are addressed by virtual path everywhere in ASGE. The bottom panel keeps the mounts that back those paths, a file explorer for what they hold, and the Log side by side.</p>
{shot("bottom-panel.png", "The bottom panel: mountpoints, the asset explorer and the Log")}
<h2>The bottom panel</h2>
<p>It has three columns, <strong>Mounts</strong>, the asset explorer and the <strong>Log</strong>, separated by splitters you can drag. Drag the panel's top edge to change its height (the Entities and Inspector panels resize from their inner edges), and use the arrow at its top-left to minimize it down to its header row and back.</p>
<h2>Steps</h2>
<ol>
  <li>In the <strong>Mounts</strong> column, click <strong>+ Add mount</strong>, type a name and pick a real directory with <strong>Browse...</strong>. That makes a virtual root. Click a mountpoint to browse it; hover it to see the real directories behind it, or right-click it to unmount one. A root the scene uses but nothing mounts is listed in yellow with a <strong>Set...</strong> button.</li>
  <li>The explorer shows the selected mountpoint one folder at a time. Click a folder to open it, and use the up arrow or the path crumbs above to go back, all the way to the mountpoint. Each item shows its name under its icon, and textures show a thumbnail.</li>
  <li>Use <strong>Load Asset...</strong> to bring in a texture, animation clip, audio clip or <code>.ttf</code> font. The explorer lists everything the editor knows about: assets some entity references, plus those you loaded explicitly (so an unused import still shows up). Right-click an asset you loaded to <strong>Remove from list</strong>.</li>
  <li>Click a file to open the <strong>Asset Inspector</strong>: absolute path, mountpoint and file size, plus a preview for the kind. A texture preview fills the window at its aspect ratio, so resize the window to see more detail.</li>
</ol>
{shot("asset-inspector-texture.png", "The Asset Inspector showing a texture")}
{kv_table([
    ("Texture", "Pixel dimensions and a preview scaled to fit the window."),
    ("Audio clip", "Duration, size, and working Play/Pause and Rewind controls."),
    ("Animation clip", "Every FrameTable field plus a live, cycling preview of its sliced frames."),
    ("Font", "A sample string rendered with the font's own glyph metrics. Fonts feed a label's Font Path; changing a label's font size re-bakes it."),
], ("Kind", "Preview"))}
<p>Next: <a href="animate-a-sprite.html">Animate a sprite</a> turns a spritesheet texture into a playable clip.</p>
"""),
    ("add-a-collider", "Add a collider",
     "Attach a Collider and draw its rect or circle directly on the viewport.",
     f"""
<h1>Add a collider</h1>
<p class="lede">Collider shapes get their own viewport interaction mode instead of raw number fields.</p>
{shot("collider-added.png", "A Collider component just added to an entity")}
<h2>Steps</h2>
<ol>
  <li>Select an entity and add a <code>Collider</code> from <strong>Add Component</strong>.</li>
  <li>Pick the shape in the <strong>Collider Shape</strong> dropdown (<em>Rect</em> or <em>Circle</em>, default Rect). The editor remembers each shape's own last dimensions per entity, so switching back and forth loses neither.{shot("collider-shape-dropdown.png", "The Collider Shape dropdown")}</li>
  <li>Click <strong>Draw Collider</strong>, then press to anchor the shape and drag to grow it: a rect defines opposite corners, a circle's drag sets its radius from the anchor. Release to commit; <kbd>Esc</kbd> restores the previous shape.{shot("collider-drawn.png", "A collider drawn on the viewport")}</li>
  <li><strong>Reset Collider</strong> zeroes the current shape's dimensions.</li>
</ol>
<p>Drawing edits the live Collider component, so the translucent overlay every collider already has shows it updating in real time.</p>
<p>Previous: <a href="arrange-the-ui.html">Arrange the UI</a> &middot; Next: <a href="animate-a-sprite.html">Animate a sprite</a>.</p>
"""),
    ("animate-a-sprite", "Animate a sprite",
     "Slice a spritesheet into clips, wire them into a state machine and play it with an Animator.",
     f"""
<h1>Animate a sprite</h1>
<p class="lede">Turn a spritesheet into clips and a state machine an Animator can play, without an external tool or hand-written TOML or XML.</p>
{shot("create-clip-modal.png", "The Create Clip modal with a grid overlay")}
<h2>Steps</h2>
<ol>
  <li>Right-click the spritesheet texture in the <a href="import-and-inspect-assets.html">asset explorer</a> and choose <strong>Create Clip</strong>.</li>
  <li>In the modal, give the clip a <strong>Name</strong> (letters, digits, <code>_</code> and <code>-</code>) and set <strong>Rows</strong> and <strong>Columns</strong>. Margins, spacing, row- or column-major order, the first frame and the frame count are optional. A bigger thumbnail shows a live grid overlay and the computed per-cell pixel size.</li>
  <li>Click <strong>Apply</strong>. The editor writes <code>&lt;image&gt;_clip_&lt;name&gt;.toml</code> next to the texture (a name that already exists is refused), then registers and selects it as a new frame table.</li>
</ol>
{shot("animation-clip-preview.png", "The frame table preview cycling through frames")}
<p>A frame table records which texture it slices (<code>m_OriginAsset</code>), so once one exists the texture's button becomes <strong>Open Clip</strong> and jumps straight to it. Importing a <code>.toml</code> by hand via Load Asset... that doesn't identify its own texture this way is rejected rather than imported half-configured.</p>
<h2>Author the state machine</h2>
<p>A frame table is one clip. Choosing between clips is the job of an animation graph, a <code>.animsm</code> file. In the asset explorer, click <strong>Add</strong>, then <strong>Create</strong> &rarr; <strong>Animation Graph</strong> (or <strong>Load Asset</strong> for an existing file). Double-click it, or use <strong>Open in Animation Graph</strong> from its row menu.</p>
<ul>
  <li>The window draws the machine as a node graph: draggable state boxes and arrows for transitions, labelled with their trigger, <code>@end</code> and flags.</li>
  <li>A side column holds the initial state, the flag, trigger and clip lists, and the selected state with its transitions. Renaming or deleting a flag, trigger, clip or state updates everything that refers to it.</li>
  <li>The engine's own loader validates every edit and shows its error inline; a machine it rejects is never written. Box positions are saved in a <code>.layout</code> file next to the machine, which the engine ignores.</li>
</ul>
{shot("animation-graph.png", "The Animation Graph window showing states, transitions and the side column")}
<h2>Bind clips to frame tables</h2>
<p>Create an <strong>Animation Clip Set</strong> from the same <strong>Create</strong> menu for a loaded machine. The clip set window lists every clip the machine declares: bind each to a loaded frame table and a frame duration. A clip the machine no longer declares is flagged. It validates and saves like the graph.</p>
<p>For a character that faces several ways, give a clip up to 8 directions with its directions combo. Each direction gets a frame table dropdown labelled by compass name or bearing, spread clockwise from north. A clip with one direction is saved as a plain <code>path</code>.</p>
{shot("clip-set-directions.png", "The Animation Clip Set window with a clip bound to several directions")}
<h2>Play it on an entity</h2>
<ol>
  <li>Add an <code>Animator</code> component to an entity that has a Sprite.</li>
  <li>Pick its <strong>Clip Set</strong> from the loaded clip sets, and set <strong>Playback Speed</strong> and <strong>Start Playing</strong>. The state and frame show read-only once the clip set resolves.{shot("animator-inspector.png", "The Animator section of the Inspector")}</li>
  <li>Open the Animation Graph window and turn on <strong>Preview</strong>. Only then does the animator run in the viewport, so editing never animates by itself.</li>
</ol>
<p>With the preview on and the entity selected, its current state is outlined in the graph, with its frame and status. A checkbox per flag and a button per trigger let you drive it by hand. The Live section also shows the heading and variant, with buttons that face the animator from N to NW to check each direction. Turning the preview off restores every animator's state and every sprite's source rect.</p>
{shot("animation-preview.png", "The Animation Graph window with Preview on, driving the selected entity")}
<p>While an Animator is playing it owns its Sprite's source rect, so the Sprite inspector shows that field as driven by the Animator. Use <strong>Reload Asset</strong> on a row after editing a file outside the editor; animators that use it are re-resolved.</p>

<p>Previous: <a href="add-a-collider.html">Add a collider</a> &middot; Next: <a href="follow-a-path.html">Make an entity follow a path</a>.</p>
"""),
    ("follow-a-path", "Make an entity follow a path",
     "Author a Path's waypoints on the viewport and make a child entity ride it.",
     f"""
<h1>Make an entity follow a path</h1>
<p class="lede">A route and its follower are two entities: a <code>Path</code> holds the waypoints, and a <code>PathFollow</code> child rides it. Waypoints are placed on the viewport rather than typed as numbers.</p>
{shot("pathfollow-waypoints.png", "Waypoints placed on the viewport")}
<h2>Steps</h2>
<ol>
  <li>Click <strong>Create Path</strong> in the Entities panel. It makes a route entity with two default waypoints.</li>
  <li>Create the mover (for example a sprite entity) and drag its row onto the route in the Entities tree. It snaps to the path start and its progress resets. Add a <code>PathFollow</code> component if it does not have one.</li>
  <li>Select the route and click <strong>Select Waypoints</strong> in its Path section. The viewport becomes a click-to-place surface.</li>
  <li>Edit the path with the mouse, then click <strong>End Selection</strong> to commit and leave the mode.</li>
</ol>
<p>The follower finds its path through its parent, so there are no entity references to wire up. If the parent is missing or has no Path, the PathFollow section shows a warning.</p>
{kv_table([
    ("Click", "Append a waypoint at the cursor's world position."),
    ("Drag a point", "Move it (a fixed screen-pixel pick radius, so it is grabbable at any zoom)."),
    ("Right-click a point", "Remove it. Waypoint 0 is locked to the route origin and cannot be moved or removed."),
    ("<kbd>Shift</kbd>", "Axis-lock: the point snaps to the previous point's X or Y, whichever is closer to the cursor."),
    ("Snap to grid", "Persistent toggle that reuses the world grid spacing."),
    ("<kbd>Esc</kbd>", "Discard everything placed this session, restoring what was there before."),
    ("End Selection", "Commit and exit the mode."),
], ("Input", "Effect"))}
<p>Waypoints can also be selected from a list in the Inspector, and the selected one has a numeric <em>Position</em> field. Points are stored local to the route's Transform, so moving the route moves the whole path.</p>
{shot("pathfollow-spline.png", "The Catmull-Rom spline overlay")}
<p>Tick <strong>Linear</strong> in the Path section for straight segments with sharp corners instead of a curve; the overlay then draws the polyline itself and <em>Resolution</em> no longer applies.</p>
<p>Waypoints stay visible as pin markers after selection ends. Outside edit mode, a real Catmull-Rom curve, the same interpolation <code>PathFollowingSystem</code> uses at runtime, overlays the straight point-to-point lines, sampled at the Path's own <em>Resolution</em>.</p>
<h2>Preview the follower</h2>
<p>Selecting a route draws a translucent ghost of every child follower's sprite at the path start and at a <strong>Preview</strong> slider position, using the sprite's real size, source rect, offsets and tangent rotation, so you can check the visible body against the line. In code, <code>PathFollowPause</code> / <code>PathFollowResume</code> stop and restart a follower in place, and <code>PathFollow::m_Heading</code> exposes the path tangent so a game can choose a facing. A PathFollow has <em>Speed</em>, an H/V offset from the line, and <em>Align Rotation</em>: turn it off to move along the path without turning the sprite to the tangent.</p>
<p>Previous: <a href="animate-a-sprite.html">Animate a sprite</a> &middot; Next: <a href="work-with-prefabs.html">Work with prefabs</a>.</p>
"""),
    ("work-with-prefabs", "Work with prefabs",
     "Save an entity and its children as a prefab, spawn copies of it into a scene and edit it later.",
     f"""
<h1>Work with prefabs</h1>
<p class="lede">A prefab is a reusable template: one root entity with its children, saved to its own file and spawned as many times as you like.</p>
<h2>Save a prefab</h2>
<ol>
  <li>Select the entity that should be the prefab's root. Its children come with it.</li>
  <li>Click <strong>Save as Prefab</strong> in the Inspector, next to Duplicate.</li>
  <li>Choose a name and a folder inside a mounted directory. The editor adds <code>.asgeprefab</code> if you leave it out.</li>
</ol>
<p><strong>Result:</strong> the prefab appears in the Assets panel with its own icon. If the entity had a parent, that link is dropped: a prefab always has exactly one root.</p>
<h2>Spawn a prefab</h2>
<ol>
  <li>Right-click the prefab in the Assets panel and choose <strong>Instantiate</strong> (needs an open project and scene).</li>
  <li>A copy of the root and all its children appears in the active scene, at the position the prefab was saved with. The root is selected and the scene is marked unsaved.</li>
</ol>
<p>Every copy is independent: changing one, or the prefab itself later, does not change the others.</p>
<h2>Edit a prefab</h2>
<ol>
  <li>Double-click the prefab, or right-click it and choose <strong>Edit Prefab</strong>. A window opens with the prefab's entity tree on the left and an Inspector for the selected entity on the right.</li>
  <li>Edit components as usual. <strong>Add Child</strong> adds a new entity under the selected one.</li>
  <li>Click <strong>Save</strong> to write the file back, reload the asset and close the window. <strong>Cancel</strong> (or the close button) discards your changes.</li>
</ol>
<p>The prefab is edited apart from your scene, so the scene does not change until you spawn the prefab again. Copies already in a scene keep the data they were spawned with. The root cannot be deleted, and there is no detach or reparent, so the prefab keeps its single root.</p>
<h2>Reference</h2>
{kv_table([
    ("Save as Prefab", "Inspector button: writes the selected entity and its children to a <code>.asgeprefab</code> file."),
    ("Instantiate", "Assets row menu: spawns an independent copy into the active scene."),
    ("Edit Prefab", "Assets row menu or double-click: opens the prefab editor window."),
    ("Reload Asset", "Assets row menu: re-reads the file the next time the prefab is used."),
    ("Load Asset", "Brings an existing <code>.asgeprefab</code> file into the Assets panel."),
], ("Item", "What it does"))}
<p>The list of prefabs is stored in the <code>.asgeproject</code> file, so save the project (<kbd>Ctrl+P</kbd>) to keep a new prefab listed. The prefab files live in your mounted folders like any other asset. How prefabs work in the engine: <a href="../engine/theory/scenes.html#prefabs">Scenes</a>.</p>
<p>Previous: <a href="follow-a-path.html">Make an entity follow a path</a> &middot; Next: <a href="design-quests.html">Design quests</a>.</p>
"""),
    ("design-quests", "Design quests",
     "Author a quest set: quests, stages, objectives, transitions, conditions and flags, with the game's own events and actions picked from lists.",
     """
<h1>Design quests</h1>
<p class="lede">The quest editor edits a whole quest set in one window: the quests and flags, the stage graph of the selected
quest, and its stages, objectives, transitions and conditions. It never links your game; it reads the game's quest types from
a small module instead. For how quests work at run time, see <a href="../engine/theory/quests.html">Quests</a>.</p>

<h2>Let the editor know your quest types</h2>
<p>Events, actions and conditions are C++ structs the game defines, so the editor has to learn them from your code. Open or
create a quest set first (next section), then:</p>
<ol>
  <li>Choose <strong>Designer &rarr; Quest &rarr; Use as Project Quest Set</strong>. The project now names this set, and the
  generated C++ project (the <code>code</code> folder next to the project file) gains <code>events/GameEvents.hpp</code>,
  <code>events/Module.cpp</code> and <code>states/RegisterQuests.cpp</code>. They are created once and are yours to edit.</li>
  <li>In <code>events/GameEvents.hpp</code>, write your event structs, reflect them with <code>ASGE_REFLECT</code>, and list them in
  the <code>QuestEvents</code> tuple. Actions and conditions derive from <code>quest::Action</code> or <code>quest::Condition</code>
  and go in <code>QuestCommands</code>.</li>
  <li>In <code>states/RegisterQuests.cpp</code>, give each action and condition its behaviour.</li>
  <li>Build the project's C++ code. The editor watches the <code>game_events</code> module and reloads the types whenever it
  is rebuilt; the status line under the toolbar says how many events, actions and conditions it found.</li>
</ol>
<p>Until a module is built the window still opens, but the Event and Action lists are empty and the status line reads
<em>No game module</em>. A field marked <code>Hidden</code> in <code>ASGE_REFLECT</code> is not offered.</p>

<h2>Create or open a quest set</h2>
""" + shot("quest-menu.png", "The Designer menu with the Quest submenu open: New Quest Set, Open Quest Set, Save All, Quest Editor and Use as Project Quest Set") + """
<ol>
  <li>Choose <strong>Designer &rarr; Quest &rarr; New Quest Set...</strong> to pick where an empty set file is written, or
  <strong>Open Quest Set...</strong> to open an existing one.</li>
  <li>Choose <strong>Designer &rarr; Quest &rarr; Quest Editor</strong> (or press <kbd>Ctrl+Q</kbd>) to show the window.
  Creating or opening a set also opens it.</li>
</ol>
<p>Quest paths inside a set are virtual paths. If the file system does not resolve one, the editor looks for a parent folder of
the set named like the first part of the path, so a set opened from outside the project still finds its quests.</p>

<h2>The window</h2>
""" + shot("quest-window.png", "The Quest Editor window: quest list and flags on the left, the stage graph in the middle, the quest inspector on the right and the Problems list below") + """
<p>Here <code>first_day</code> is marked <code>(!)</code> in the list, and Problems says why.</p>
""" + kv_table([
    ("Toolbar", "<strong>Open...</strong> and <strong>Save All</strong>, then the set's path (with <code>*</code> while unsaved) and the latest status message."),
    ("Left", "The quests of the set (a <code>(!)</code> marks one with a problem), <strong>New quest</strong> and <strong>Remove</strong>, then the set's flags."),
    ("Centre", "The stage graph of the selected quest."),
    ("Right", "The selected stage; with no stage selected, the quest itself."),
    ("Bottom", "<strong>Problems</strong>: what the engine's loader would say about each quest. Click one to select that quest."),
]) + """
<h2>Add a quest</h2>
<ol>
  <li>Click <strong>New quest</strong>. It appears as <code>new_quest</code> with a title, and its file sits next to the set.</li>
  <li>With no stage selected (click the empty graph), set its <strong>Id</strong> and <strong>Title</strong> on the right.
  The set lists a quest by its id, and a quest not yet saved is filed as <code>&lt;id&gt;.xml</code>.</li>
</ol>

<h2>Build the stage graph</h2>
<ol>
  <li>Right-click the empty graph and choose <strong>Add Stage</strong>. The first stage of a quest is its start.</li>
  <li>Drag a stage to move it; drag the background (or the middle button) to pan.</li>
  <li>Right-click a stage for its menu: <strong>Set Initial</strong> (makes it the only start), <strong>Next Stage</strong> (pick the stage that follows),
  <strong>Add Transition To</strong> and <strong>Delete</strong>.</li>
</ol>
""" + shot("quest-graph-menu.png", "The right-click menu of a stage: Set Initial, Next Stage, Add Transition To and Delete") + shot("quest-graph.png", "A quest's stage graph: the start stage outlined in green, a grey arrow to the next stage, and a final stage outlined in red") + kv_table([
    ("Grey arrow", "The stage's <em>next</em>: where the quest goes when its objectives are done."),
    ("Orange arrow, numbered", "A transition. Numbers show the order they are checked; the first whose conditions hold wins, otherwise the grey arrow is followed."),
    ("Green outline", "The initial stage (the label says <em>start</em>)."),
    ("Red inner outline", "A final stage (the label says <em>end</em>). Reaching it completes the quest."),
], ("On the graph", "Meaning")) + """

<h2>Edit a stage</h2>
<p>Select a stage to edit it on the right.</p>
""" + shot("quest-stage-inspector.png", "The stage inspector: id, next stage, Initial and Final, description, and the objectives with an event, a count, Optional and one filter box per event field") + """
""" + kv_table([
    ("Id, Next, Initial, Final, Description", "Renaming a stage updates every <em>next</em> and transition that pointed at it. A quest needs exactly one initial stage."),
    ("Objectives", "<strong>+ Objective</strong>. Pick the <strong>Event</strong>, set the <strong>Count</strong> and tick <strong>Optional</strong> if it should not be required. One box appears per field of the event: a value there is a filter, and an empty one matches anything."),
    ("On enter", "<strong>+ Set flag</strong> sets a flag when the stage is entered; <strong>+ Action</strong> runs one of your actions, with one box per argument."),
    ("Transitions", "<strong>+ Transition</strong>. Choose <strong>Go to</strong> a stage and add conditions; all of them must hold. Transitions are checked top to bottom."),
], ("Section", "What it does")) + """

<h2>Edit the quest itself</h2>
<p>Click the empty graph to deselect the stage. The right-hand side then edits:</p>
""" + shot("quest-inspector.png", "The quest inspector: id and title, then Prerequisites, Excludes and Fails if, each with an add button") + """
""" + kv_table([
    ("Prerequisites", "Conditions that must hold before the quest can start."),
    ("Excludes", "Quests that become locked once this one starts."),
    ("Fails if", "Events that fail the quest while it is active, with filters like an objective's."),
]) + """

<h2>Conditions</h2>
<p>Prerequisites and transitions use the same condition editor. <strong>+ Condition</strong> offers:</p>
""" + kv_table([
    ("Flag", "A world flag, set or not set."),
    ("QuestCompleted / QuestStatus", "Another quest of the set, completed or in a chosen state."),
    ("Condition", "One of your own conditions, with its arguments."),
    ("Not / AllOf / AnyOf", "Group other conditions. They open as a tree: add conditions inside them, and remove one with its <strong>x</strong> button."),
]) + """

<h2>Flags</h2>
<p>The left column lists the set's flags. <strong>+ Flag</strong> adds one and its text box is the flag's name. Flags then appear
in the lists of <strong>Set flag</strong> and of the <strong>Flag</strong> condition, so you pick them instead of typing. All
flags start unset.</p>

<h2>Problems and saving</h2>
<ul>
  <li><strong>Problems</strong> is the engine's own loader run on each quest, so a quest that lists here would fail to load in the
  game. Values are also checked against the field's type: a number field rejects text. Names such as
  <code>target="wolf"</code> are only fully checked when the game loads the quest.</li>
  <li><strong>Save All</strong> (also under <strong>Designer &rarr; Quest</strong>) always writes, even with problems, so you can
  save half-finished work. It writes every quest file, a <code>.layout</code> file next to each with the stage positions, and the
  set file.</li>
</ul>

<p><strong>Result:</strong> a quest set the game loads with <code>QuestManager::LoadQuestSet</code>, and, with
<strong>Use as Project Quest Set</strong>, the generated game already does so at startup.</p>
<p>Previous: <a href="work-with-prefabs.html">Work with prefabs</a>.</p>
"""),
]

INDEX = f"""
<h1>Level editor</h1>
<p class="lede"><code>asge-editor</code> is a native ImGui-based editor for authoring ASGE scenes visually: place and configure
entities, wire up components, manage textures, animations and audio, and organise a project's scenes, without hand-writing TOML.
It is a plain executable built from the same CMake tree as the engine.</p>
{shot("hero.png", "The asge-editor window")}
<p>Native installers for Windows (<code>.exe</code>), Linux (<code>.deb</code>) and macOS (<code>.dmg</code>) ship with every
tagged release: see <a href="../releases.html">Releases</a>.</p>
<h2>Build from source</h2>
{code_card("build just the editor", "bash", BUILD_SNIPPET)}
<p>The editor never links against or depends on <code>Game</code>/<code>IGameState</code>: it drives <code>asge::ecs::Registry</code>,
<code>SceneManager</code>, <code>AssetManager</code> and <code>IRenderer</code> directly. See
<a href="../engine/getting-started.html">Getting Started</a> for the full build setup.</p>
<h2>Guide</h2>
<div class="grid">
""" + "\n".join(
    f'<a class="card" href="{slug}.html"><h3>{html.escape(title)}</h3><p>{html.escape(summary)}</p></a>'
    for slug, title, summary, _ in TASKS
) + "\n</div>\n"

PAGES = {"editor/index.html": register(Page(
    "editor/index.html", "Editor overview", "editor", "Guide",
    "asge-editor is a native ImGui-based editor for authoring ASGE scenes visually.",
))}
# Submenu of each guide in the sidebar; the overview stays at the top level.
SUBMENU = {
    "Getting started": ["create-a-project", "work-with-scenes", "navigate-the-viewport", "configure-the-game-window"],
    "Building scenes": ["add-entities-and-components", "add-a-collider", "arrange-the-ui", "follow-a-path", "work-with-prefabs"],
    "Assets and animation": ["import-and-inspect-assets", "animate-a-sprite"],
    "Gameplay design": ["design-quests"],
}
_SUB_OF = {slug: sub for sub, slugs in SUBMENU.items() for slug in slugs}
for _slug, _title, _summary, _ in TASKS:
    PAGES[f"editor/{_slug}.html"] = register(Page(
        f"editor/{_slug}.html", _title, "editor", "Guide", _summary, _SUB_OF.get(_slug, "")))


def build() -> dict[str, str]:
    out = {"editor/index.html": render_page(page=PAGES["editor/index.html"], body=INDEX)}
    for slug, _title, _summary, body in TASKS:
        path = f"editor/{slug}.html"
        out[path] = render_page(page=PAGES[path], body=body)
    return out

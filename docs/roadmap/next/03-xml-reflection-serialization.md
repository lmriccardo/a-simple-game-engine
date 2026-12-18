# XML reflection serialization

## Goal
Run the reflection walk against XML, so a reflected struct can be written to and read
from an XML file without a hand-written loader. The TOML walk shipped in
[reflection-driven serialization](../done/reflection-driven-serialization.md).

**Why it is next:** it is the other half of that work. It waits for a real consumer,
because XML has no arrays and the list format is better chosen against a real file.

## Depends on
Reflection-driven serialization, done. Own branch and PR.

## Design
- The walk is the one in `Game/Scene/ReflectSerializer.hpp`, written against the TOML
  table. Make it a template over a small archive (`Write(key, value)`, `Read(key, value&)`,
  `BeginTable(key)`), with TOML and XML as the two implementations. Do this when the XML
  one exists, not before.
- Leaves, enums, reflected structs and optionals map to attributes and child elements.
- Lists need a rule for the three shapes the TOML walk renders: a leaf array, a `Float2`
  list (two parallel arrays) and an array of tables. Repeated child elements, or
  delimited text for leaves, are the candidates.
- A type-erased description of a list in `FieldInfo` (element type, size, append) so the
  inspector can draw lists of a module's types. Only if the editor needs it by then.

## Tasks
- [ ] Pick the first XML consumer (quest files or animation clip sets) and its layout (small)
- [ ] Archive interface and the XML implementation (medium)
- [ ] List rendering in XML (medium)
- [ ] Convert the consumer's types, deleting their hand-written loaders (medium)

## Tests
Round trip per field type; a missing attribute keeps the default; each list shape; the
consumer's existing files still load.

## Risks and open questions
- Which XML files are worth converting, and whether their layouts fit the walk.
- Attribute or child element for each field kind, and how names map to element names.

## Out of scope
The TOML walk, and anything that needs entity or asset references.

## Done when
One real XML format loads and saves through the walk, with its hand-written loader removed.

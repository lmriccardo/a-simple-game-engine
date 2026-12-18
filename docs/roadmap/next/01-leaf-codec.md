# Leaf codec

## Goal
One place that knows how a leaf type (bool, integers, floats, string, name ids) turns
into a format-neutral value and back. TOML, XML, the inspector, the console and the
quest editor each keep their own copy today.

**Why it is next:** reflection-driven serialization needs it, and it closes the quest
editor's last gap (checking name and custom values).

## Depends on
Field attributes, done (see [reflection](../done/reflection.md)). Own branch and PR: it
changes the engine's reflection layer, not only quests.

## Design
- `Scalar = variant<bool, int64, uint64, double, String>` and
  `ScalarKind { Bool, Int, UInt, Float, String }`.
- `LeafCodec { kind, FromScalar(void*, Scalar), ToScalar(void const*) }` per `TypeId`.
  `FromScalar` range-checks with `std::in_range`; a null out pointer only checks, so
  validation needs no scratch object.
- `CodecRegistry`, separate from `TypeRegistry` (which holds reflected classes only),
  keyed by `TypeId`. Built-ins: bool, every integer width, float, double, string.
- `ParseScalar(kind, text)` and `FormatScalar(scalar)` are the text path
  (`from_chars` / `to_chars`) for XML attributes, the console and quest filters.
- Each format renders a `Scalar` its own way: TOML natively (typed), XML as attribute
  text. The adapters live in the format layers; reflection never depends on a format.
- Floats accept int scalars (TOML `y = 528` reads as `528.0`, as
  `TOMLTableView::Get(float)` does today). TOML has no uint64: store int64 when it fits.
- `std::function` inside the codec so a name-table codec can capture its `NameTable`.
  A module's codecs are dropped on unload, as `RecordingRegistry` does for types.

## Tasks
- [ ] `Scalar`, `ScalarKind`, `LeafCodec` and the built-in codecs (small)
- [ ] `CodecRegistry` and module unload cleanup (small)
- [ ] `ParseScalar` / `FormatScalar` (small)
- [ ] TOML adapter: `Scalar` to and from `TOMLTableView` (small)
- [ ] XML adapter: `Scalar` to and from attribute text (small)
- [ ] Move `QuestFilterTypes` onto the codec: decode, then compare with `==`; only name
      tables keep a custom match (medium)
- [ ] Editor: check name and custom values through the codec (small)

## Tests
Round trip per built-in type; out-of-range and wrong-kind rejection; null out pointer
only validates; float from int; text path edge cases (`1e3`, trailing junk, empty).

## Risks and open questions
- Is `Scalar` too heavy for per-frame inspector drawing? A kind plus raw buffer is
  cheaper but harder to use. Measure before changing.
- Where it lives: `Core/Meta/Reflection/Codec.hpp` plus a `.cpp` for the built-ins.
- Whether enums (name to value) get a kind now or later.

## Out of scope
Containers (`vector`, arrays) stay format-specific: TOML native arrays, XML repeated
elements or delimited text.

## Done when
`QuestFilterTypes` and the TOML and XML adapters use the codec, no leaf conversion is
duplicated, and the quest editor validates name and custom values.

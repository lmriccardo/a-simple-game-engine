#include <array>
#include <ASGE/Core/Math/Geometry/Angle.hpp>
#include <ASGE/Game/Systems/RenderSystem.hpp>
#include <ASGE/Game/Components/Animator.hpp>
#include <ASGE/Game/Systems/AnimatorSystem.hpp>
#include <ASGE/Game/Assets/AssetManager.hpp>
#include <ASGE/Core/Filesystem/VirtualFileSystem.hpp>
#include <ASGE/Game/Signals.hpp>
#include <ASGE/Game/Components/Camera.hpp>
#include <ASGE/Game/Components/Hierarchy.hpp>
#include <ASGE/Game/Components/PathFollow.hpp>
#include <ASGE/Game/Components/Velocity.hpp>
#include <ASGE/Game/Components/RenderInfo.hpp>
#include <ASGE/Game/Components/UI/UIButton.hpp>
#include <ASGE/Game/Components/UI/UILabel.hpp>
#include <ASGE/Game/Components/UI/UICheckbox.hpp>
#include <ASGE/Game/Components/UI/UISlider.hpp>
#include <ASGE/Game/Components/UI/UIPanel.hpp>
#include <ASGE/Game/Components/UI/UIStateAppearance.hpp>
#include <ASGE/Game/Components/UI/UIProgressBar.hpp>
#include <ASGE/Game/Components/UI/Common.hpp>
#include <ASGE/Game/Resources/ActiveCamera.hpp>
#include <ASGE/Game/Resources/ScreenFade.hpp>
#include <ASGE/Game/Resources/HitEntry.hpp>
#include <ASGE/Core/ECS/Registry.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <vector>

namespace
{

using asge::Result;
using asge::ecs::Entity;
using asge::ecs::Registry;
using asge::game::components::Animator;
using asge::game::components::AnimStatus;
using asge::game::components::AttachChild;
using asge::game::components::Camera;
using asge::game::components::RenderInfo;
using asge::game::components::Sprite;
using asge::game::components::Transform;
using asge::game::components::UIButton;
using asge::game::components::UICheckbox;
using asge::game::components::UISlider;
using asge::game::components::UIPanel;
using asge::game::components::UILabel;
using asge::game::components::VerticalAlign;
using asge::game::components::UIRect;
using asge::game::components::Interactable;
using asge::game::resources::ActiveCamera;
using asge::game::resources::HitEntry;
using asge::game::resources::ScreenFade;
using asge::game::resources::UIHitList;

// Minimal ITexture stub that just reports a fixed size -- no SDL/GPU
// resource, so RenderSystem can be exercised without a real renderer.
class FakeTexture final : public asge::video::ITexture
{
public:
    explicit FakeTexture(asge::math::Int2 inSize) : m_Size(inSize) {}

    [[nodiscard]] asge::math::Int2 Size() const noexcept override { return m_Size; }
    [[nodiscard]] void* NativeHandle() const noexcept override { return nullptr; }
    [[nodiscard]] bool IsValid() const noexcept override { return true; }

    void SetColorMod(asge::graphics::RGBA_Color inColor) noexcept override { m_ColorMods.push_back(inColor); }

    void SetBlendMode(asge::video::BlendMode inMode) noexcept override
    {
        m_BlendModes.push_back(inMode);
        m_BlendMode = inMode;
    }
    [[nodiscard]] asge::Result<asge::video::BlendMode> GetBlendMode() const noexcept override
    {
        return asge::Result<asge::video::BlendMode>::Ok(m_BlendMode);
    }

    [[nodiscard]] Result<asge::graphics::RGBA_Color> GetColorMod() const noexcept override
    {
        return Result<asge::graphics::RGBA_Color>::Ok(asge::graphics::RGBA_Color{});
    }

    std::vector<asge::graphics::RGBA_Color> m_ColorMods; // every SetColorMod call, in order
    std::vector<asge::video::BlendMode> m_BlendModes;    // every SetBlendMode call, in order
    asge::video::BlendMode m_BlendMode{ asge::video::BlendMode::Alpha }; // current mode

private:
    asge::math::Int2 m_Size;
};

// IRenderer stub recording every DrawTexture(src, dest) / DrawTexture(dest)
// call it receives, so tests can assert on the destRect RenderSystem
// computed without needing a real window/GPU.
class RecordingRenderer final : public asge::video::IRenderer
{
public:
    struct DrawCall
    {
        asge::math::Rect m_DestRect;         // set for a rect-based DrawTexture call, untouched otherwise
        bool m_HadSourceRect;                // rect-based DrawTexture only: whether it was the srcRect+destRect overload
        bool m_WasAffine{false};             // true for either DrawTextureAffine overload
        bool m_AffineHadSourceRect{false};   // affine only: whether it was the srcRect-taking overload
        asge::math::Float2 m_Origin{};       // affine only
        asge::math::Float2 m_Right{};        // affine only
        asge::math::Float2 m_Down{};         // affine only
        asge::video::Camera m_CameraAtDraw{}; // renderer's camera at the moment this call was made
    };

    // Recorded separately from DrawCall -- UIButton draws via DrawRect,
    // never DrawTexture*, so it needs its own color/fill assertions.
    struct RectCall { asge::math::Rect m_Rect; asge::graphics::RGBA_Color m_Color; bool m_Fill; };

    // UILabel draws via DrawString, never DrawTexture*/DrawRect either.
    struct StringCall { std::string m_Text; asge::math::Float2 m_Position; };

    // UISlider's thumb draws via DrawCircle.
    struct CircleCall { asge::math::Int2 m_Center; int m_Radius; asge::graphics::RGBA_Color m_Color; bool m_Fill; };

    mutable int m_NineGridCalls{0};
    mutable asge::math::Rect m_LastNineSrc{}, m_LastNineDst{};
    mutable std::array<float, 4> m_LastNineMargins{};
    mutable std::vector<CircleCall> m_CircleCalls;
    mutable std::vector<DrawCall> m_Calls;
    mutable std::vector<RectCall> m_RectCalls;
    mutable std::vector<StringCall> m_StringCalls;

    void Clear(asge::graphics::RGBA_Color const&) const override {}

    void DrawRect(asge::math::Rect const& inRect,
        asge::graphics::RGBA_Color const& inColor, bool inFill) const override
    {
        m_RectCalls.push_back({ inRect, inColor, inFill });
    }

    void DrawLine(asge::math::Float2 const&, asge::math::Float2 const&,
        asge::graphics::RGBA_Color const&) const override {}
    void DrawCircle(asge::math::Int2 const& inCenter, int inRadius,
        asge::graphics::RGBA_Color const& inColor, bool inFill) const override
    {
        m_CircleCalls.push_back({ inCenter, inRadius, inColor, inFill });
    }

    void DrawTexture(asge::video::ITexture const&, asge::math::Rect const& inDestRect) const noexcept override
    {
        m_Calls.push_back({ inDestRect, false, false, false, {}, {}, {}, m_Camera });
    }

    void DrawTexture(asge::video::ITexture const&, asge::math::Float2 const&) const noexcept override {}

    void DrawTexture(asge::video::ITexture const&, asge::math::Rect const&,
        asge::math::Rect const& inDestRect) const noexcept override
    {
        m_Calls.push_back({ inDestRect, true, false, false, {}, {}, {}, m_Camera });
    }

    void DrawTexture9Grid(asge::video::ITexture const&, asge::math::Rect const& inSrc, float inL, float inR, float inT,
        float inB, asge::math::Rect const& inDst) const noexcept override
    {
        ++m_NineGridCalls; m_LastNineSrc = inSrc; m_LastNineDst = inDst; m_LastNineMargins = { inL, inR, inT, inB };
    }
    void DrawTextureTiled(asge::video::ITexture const&, float, asge::math::Rect const&) const noexcept override {}
    void DrawTextureAffine(asge::video::ITexture const&, asge::math::Float2 const& inOrigin,
        asge::math::Float2 const& inRight, asge::math::Float2 const& inDown) const noexcept override
    {
        m_Calls.push_back({ {}, false, true, false, inOrigin, inRight, inDown, m_Camera });
    }

    void DrawTextureAffine(asge::video::ITexture const&, asge::math::Rect const&, asge::math::Float2 const& inOrigin,
        asge::math::Float2 const& inRight, asge::math::Float2 const& inDown) const noexcept override
    {
        m_Calls.push_back({ {}, false, true, true, inOrigin, inRight, inDown, m_Camera });
    }
    void DrawString(asge::str::StringView inText, asge::media::Font const&, asge::video::ITexture&,
        asge::math::Float2 const& inPosition, asge::graphics::RGBA_Color const&) const noexcept override
    {
        m_StringCalls.push_back({ std::string(inText), inPosition });
    }

    void Present() const override {}

    [[nodiscard]] std::unique_ptr<asge::video::ITexture> CreateTexture(
        asge::media::Image const&) const noexcept override { return nullptr; }

    [[nodiscard]] bool IsValid() const override { return true; }
    [[nodiscard]] void* NativeHandle() const noexcept override { return nullptr; }

    [[nodiscard]] std::unique_ptr<asge::video::ITexture> CreateRenderTarget(
        asge::math::Int2) const noexcept override { return nullptr; }
    void SetRenderTarget(asge::video::ITexture*) const noexcept override {}

    void SetCamera(asge::video::Camera const& inCamera) override { m_Camera = inCamera; }
    [[nodiscard]] asge::video::Camera const& GetCamera() const override { return m_Camera; }
    void SetViewport(asge::video::Viewport const& inViewport) override { m_Viewport = inViewport; }
    [[nodiscard]] asge::video::Viewport const& GetViewport() const override { return m_Viewport; }

private:
    asge::video::Camera   m_Camera{};
    // Large enough that every existing test's small, arbitrary coordinates
    // stay inside RenderSystem's visible-rect culling (see VisibleWorldRect)
    // without each test needing its own SetViewport call -- mirrors
    // SDLRenderer now defaulting its viewport to the real window size
    // instead of zero (see SDLRendererCameraTests.cpp's
    // DefaultViewport_MatchesTheWindowSize).
    asge::video::Viewport m_Viewport{ 0.0f, 0.0f, 800.0f, 600.0f };
};

// ─── RenderSystem — whole-texture sprites (no source rect) ─────────────────────

TEST(RenderSystemTest, NoSourceRect_DestRectSizedFromFullTextureScaled)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 64, 32 });
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {10.0f, 20.0f}, .m_WorldScale = {2.0f, 3.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &texture }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 1u);
    EXPECT_FALSE(renderer.m_Calls[0].m_HadSourceRect);
    auto const& destRect = renderer.m_Calls[0].m_DestRect;
    EXPECT_FLOAT_EQ(destRect.m_X, 10.0f);
    EXPECT_FLOAT_EQ(destRect.m_Y, 20.0f);
    EXPECT_FLOAT_EQ(destRect.m_Width, 128.0f); // 64 * 2
    EXPECT_FLOAT_EQ(destRect.m_Height, 96.0f);  // 32 * 3
}

// ─── RenderSystem — cropped sprites (source rect set) ───────────────────────────

TEST(RenderSystemTest, SourceRectSet_DestRectSizedFromSourceRectNotFullTexture)
{
    Registry registry;
    // A 256x256 spritesheet, cropped down to one 32x32 cell -- exactly the
    // regression from issue #35.
    FakeTexture texture(asge::math::Int2{ 256, 256 });
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {5.0f, 5.0f}, .m_WorldScale = {2.0f, 2.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{
        .m_Texture = &texture,
        .m_SourceRect = asge::math::Rect{ 64.0f, 0.0f, 32.0f, 32.0f }
    }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 1u);
    EXPECT_TRUE(renderer.m_Calls[0].m_HadSourceRect);
    auto const& destRect = renderer.m_Calls[0].m_DestRect;
    EXPECT_FLOAT_EQ(destRect.m_X, 5.0f);
    EXPECT_FLOAT_EQ(destRect.m_Y, 5.0f);
    // Must come from the 32x32 source cell * scale, not the 256x256 sheet.
    EXPECT_FLOAT_EQ(destRect.m_Width, 64.0f); // 32 * 2
    EXPECT_FLOAT_EQ(destRect.m_Height, 64.0f); // 32 * 2
}

TEST(RenderSystemTest, SourceRectAndFullTextureEntities_EachDestRectComputedIndependently)
{
    Registry registry;
    FakeTexture sheet(asge::math::Int2{ 256, 256 });
    FakeTexture standalone(asge::math::Int2{ 16, 16 });
    RecordingRenderer renderer;

    auto cropped = registry.CreateEntity();
    ASSERT_TRUE(cropped.IsOk());
    ASSERT_TRUE(registry.AddComponent(cropped.Value(),
        Transform{ .m_WorldCoordinates = {0.0f, 0.0f}, .m_WorldScale = {1.0f, 1.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(cropped.Value(), Sprite{
        .m_Texture = &sheet,
        .m_SourceRect = asge::math::Rect{ 0.0f, 0.0f, 32.0f, 32.0f }
    }).IsOk());

    auto whole = registry.CreateEntity();
    ASSERT_TRUE(whole.IsOk());
    ASSERT_TRUE(registry.AddComponent(whole.Value(),
        Transform{ .m_WorldCoordinates = {0.0f, 0.0f}, .m_WorldScale = {1.0f, 1.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(whole.Value(), Sprite{ .m_Texture = &standalone }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 2u);
    for (auto const& call : renderer.m_Calls)
    {
        // Cropped entity's 32x32 source cell must not leak its size onto
        // the uncropped entity's destRect (or vice versa).
        float const expected = call.m_HadSourceRect ? 32.0f : 16.0f;
        EXPECT_FLOAT_EQ(call.m_DestRect.m_Width, expected);
        EXPECT_FLOAT_EQ(call.m_DestRect.m_Height, expected);
    }
}

// ─── RenderSystem — layer ordering ──────────────────────────────────────────────

TEST(RenderSystemTest, Layer_LowerLayerDrawnBeforeHigherLayer)
{
    // Draw order is driven by the RenderInfo component, not Sprite.
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 10, 10 });
    RecordingRenderer renderer;

    auto high = registry.CreateEntity();
    ASSERT_TRUE(high.IsOk());
    ASSERT_TRUE(registry.AddComponent(high.Value(),
        Transform{ .m_WorldCoordinates = {100.0f, 0.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(high.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(high.Value(), RenderInfo{ .m_Layer = 5 }).IsOk());

    auto low = registry.CreateEntity();
    ASSERT_TRUE(low.IsOk());
    ASSERT_TRUE(registry.AddComponent(low.Value(),
        Transform{ .m_WorldCoordinates = {200.0f, 0.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(low.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(low.Value(), RenderInfo{ .m_Layer = 1 }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 2u);
    // Layer 1 (low) must draw before layer 5 (high) regardless of creation order.
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_DestRect.m_X, 200.0f);
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_DestRect.m_X, 100.0f);
}

// ─── RenderSystem — y-sort within a layer ───────────────────────────────────────

TEST(RenderSystemTest, YSort_SortsByBottomEdgeWithinSameLayer)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 10, 10 }); // Fixed 10-tall, so bottom edge = y + 10
    RecordingRenderer renderer;

    auto front = registry.CreateEntity(); // Higher on screen -> lower bottom edge -> drawn first
    ASSERT_TRUE(front.IsOk());
    ASSERT_TRUE(registry.AddComponent(front.Value(),
        Transform{ .m_WorldCoordinates = {2.0f, 10.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(front.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(front.Value(), RenderInfo{ .m_YSort = true }).IsOk());

    auto back = registry.CreateEntity(); // Created first, but lower on screen -> drawn last
    ASSERT_TRUE(back.IsOk());
    ASSERT_TRUE(registry.AddComponent(back.Value(),
        Transform{ .m_WorldCoordinates = {1.0f, 100.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(back.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(back.Value(), RenderInfo{ .m_YSort = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 2u);
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_DestRect.m_X, 2.0f);
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_DestRect.m_X, 1.0f);
}

TEST(RenderSystemTest, YSort_SortOffsetY_ShiftsWhereTheSpriteSortsAgainstItsBottomEdge)
{
    Registry registry;
    FakeTexture tall(asge::math::Int2{ 10, 170 });
    FakeTexture playerTexture(asge::math::Int2{ 10, 62 });
    RecordingRenderer renderer;

    auto car = registry.CreateEntity(); // key 396 + 170 = 566 without the offset, 519 with it
    ASSERT_TRUE(car.IsOk());
    ASSERT_TRUE(registry.AddComponent(car.Value(), Transform{ .m_WorldCoordinates = {1.0f, 396.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(car.Value(), Sprite{ .m_Texture = &tall }).IsOk());
    ASSERT_TRUE(registry.AddComponent(car.Value(), RenderInfo{ .m_YSort = true, .m_SortOffsetY = -47.0f }).IsOk());

    auto player = registry.CreateEntity(); // key 489 + 62 = 551: below the car's visible edge
    ASSERT_TRUE(player.IsOk());
    ASSERT_TRUE(registry.AddComponent(player.Value(), Transform{ .m_WorldCoordinates = {2.0f, 489.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(player.Value(), Sprite{ .m_Texture = &playerTexture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(player.Value(), RenderInfo{ .m_YSort = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 2u);
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_DestRect.m_X, 1.0f); // car first, so the player draws on top of it
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_DestRect.m_X, 2.0f);
    EXPECT_TRUE(asge::game::systems::IsDrawnAbove(registry, player.Value(), car.Value()));
}

TEST(RenderSystemTest, YSort_SortOffsetY_DefaultsToTheBottomEdgeSoExistingScenesAreUnchanged)
{
    Registry registry;
    FakeTexture tall(asge::math::Int2{ 10, 170 });
    FakeTexture playerTexture(asge::math::Int2{ 10, 62 });
    RecordingRenderer renderer;

    auto car = registry.CreateEntity();
    ASSERT_TRUE(car.IsOk());
    ASSERT_TRUE(registry.AddComponent(car.Value(), Transform{ .m_WorldCoordinates = {1.0f, 396.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(car.Value(), Sprite{ .m_Texture = &tall }).IsOk());
    ASSERT_TRUE(registry.AddComponent(car.Value(), RenderInfo{ .m_YSort = true }).IsOk());

    auto player = registry.CreateEntity();
    ASSERT_TRUE(player.IsOk());
    ASSERT_TRUE(registry.AddComponent(player.Value(), Transform{ .m_WorldCoordinates = {2.0f, 489.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(player.Value(), Sprite{ .m_Texture = &playerTexture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(player.Value(), RenderInfo{ .m_YSort = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 2u);
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_DestRect.m_X, 2.0f); // player's key 551 < car's 566: the old behaviour
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_DestRect.m_X, 1.0f);
}

TEST(RenderSystemTest, InheritSortFromParent_UsesTheOwnersSortOffsetNotTheChildsOwn)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 10, 10 });
    RecordingRenderer renderer;

    // The parent sorts at y 10 + 100 (its offset); the child's own offset must not matter.
    auto parent = registry.CreateEntity();
    ASSERT_TRUE(parent.IsOk());
    ASSERT_TRUE(registry.AddComponent(parent.Value(), Transform{ .m_WorldCoordinates = {0.0f, 10.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(parent.Value(), RenderInfo{ .m_YSort = true, .m_SortOffsetY = 100.0f }).IsOk());

    auto child = registry.CreateEntity();
    ASSERT_TRUE(child.IsOk());
    ASSERT_TRUE(registry.AddComponent(child.Value(), Transform{ .m_WorldCoordinates = {1.0f, 20.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(child.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(child.Value(),
        RenderInfo{ .m_InheritSortFromParent = true, .m_SortOffsetY = -1000.0f }).IsOk());
    AttachChild( registry, parent.Value(), child.Value() );

    auto sibling = registry.CreateEntity(); // key 50 + 10 = 60: above the parent's 110, below nothing else
    ASSERT_TRUE(sibling.IsOk());
    ASSERT_TRUE(registry.AddComponent(sibling.Value(), Transform{ .m_WorldCoordinates = {2.0f, 50.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(sibling.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(sibling.Value(), RenderInfo{ .m_YSort = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 2u);
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_DestRect.m_X, 2.0f); // sibling (60) before the child (parent's 110)
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_DestRect.m_X, 1.0f);
}

TEST(RenderSystemTest, YSort_TiedBottomEdge_FallsBackToEntityIndex)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 10, 10 });
    RecordingRenderer renderer;

    auto first = registry.CreateEntity();
    ASSERT_TRUE(first.IsOk());
    ASSERT_TRUE(registry.AddComponent(first.Value(),
        Transform{ .m_WorldCoordinates = {1.0f, 10.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(first.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(first.Value(), RenderInfo{ .m_YSort = true }).IsOk());

    auto second = registry.CreateEntity();
    ASSERT_TRUE(second.IsOk());
    ASSERT_TRUE(registry.AddComponent(second.Value(),
        Transform{ .m_WorldCoordinates = {2.0f, 10.0f} }).IsOk()); // Same bottom edge as `first`
    ASSERT_TRUE(registry.AddComponent(second.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(second.Value(), RenderInfo{ .m_YSort = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 2u);
    // Bottom edges tie, so creation order (entity index) decides.
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_DestRect.m_X, 1.0f);
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_DestRect.m_X, 2.0f);
}

TEST(RenderSystemTest, YSort_MixedWithNonYSortSprite_EitherOptingInSortsBothByY)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 10, 10 });
    RecordingRenderer renderer;

    // Created first, no y-sort, but sits lower on screen (larger bottom edge).
    auto plain = registry.CreateEntity();
    ASSERT_TRUE(plain.IsOk());
    ASSERT_TRUE(registry.AddComponent(plain.Value(),
        Transform{ .m_WorldCoordinates = {1.0f, 100.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(plain.Value(), Sprite{ .m_Texture = &texture }).IsOk());

    // Created second, opts into y-sort, and sits higher on screen.
    auto sorted = registry.CreateEntity();
    ASSERT_TRUE(sorted.IsOk());
    ASSERT_TRUE(registry.AddComponent(sorted.Value(),
        Transform{ .m_WorldCoordinates = {2.0f, 10.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(sorted.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(sorted.Value(), RenderInfo{ .m_YSort = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 2u);
    // Either side opting into y-sort is enough to order the pair by bottom
    // edge -- creation order alone (which would put `plain` first) is not used.
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_DestRect.m_X, 2.0f);
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_DestRect.m_X, 1.0f);
}

TEST(RenderSystemTest, NoYSort_SameLayer_PreservesEntityCreationOrderRegardlessOfY)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 10, 10 });
    RecordingRenderer renderer;

    // Created first but sits lower on screen than `second` -- without
    // y-sort, creation order must win, not vertical position.
    auto first = registry.CreateEntity();
    ASSERT_TRUE(first.IsOk());
    ASSERT_TRUE(registry.AddComponent(first.Value(),
        Transform{ .m_WorldCoordinates = {1.0f, 100.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(first.Value(),
        Sprite{ .m_Texture = &texture }).IsOk());

    auto second = registry.CreateEntity();
    ASSERT_TRUE(second.IsOk());
    ASSERT_TRUE(registry.AddComponent(second.Value(),
        Transform{ .m_WorldCoordinates = {2.0f, 10.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(second.Value(),
        Sprite{ .m_Texture = &texture }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 2u);
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_DestRect.m_X, 1.0f);
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_DestRect.m_X, 2.0f);
}

// ─── RenderSystem — screen space ────────────────────────────────────────────────

TEST(RenderSystemTest, ScreenSpace_DrawsAfterWorldSpaceRegardlessOfLayer)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 10, 10 });
    RecordingRenderer renderer;

    // Low world-space layer, but screen space always sorts last.
    auto world = registry.CreateEntity();
    ASSERT_TRUE(world.IsOk());
    ASSERT_TRUE(registry.AddComponent(world.Value(),
        Transform{ .m_WorldCoordinates = {1.0f, 0.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(world.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(world.Value(), RenderInfo{ .m_Layer = -100 }).IsOk());

    auto screen = registry.CreateEntity();
    ASSERT_TRUE(screen.IsOk());
    ASSERT_TRUE(registry.AddComponent(screen.Value(),
        Transform{ .m_WorldCoordinates = {2.0f, 0.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(screen.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(screen.Value(), RenderInfo{ .m_Layer = 100, .m_ScreenSpace = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 2u);
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_DestRect.m_X, 1.0f); // world-space first...
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_DestRect.m_X, 2.0f); // ...screen-space on top
}

TEST(RenderSystemTest, ScreenSpace_BypassesCulling_DrawnEvenFarOutsideTheViewport)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer; // visible world rect is {0,0,800,600}

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {5000.0f, 5000.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), RenderInfo{ .m_ScreenSpace = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_EQ(renderer.m_Calls.size(), 1u);
}

TEST(RenderSystemTest, ScreenSpace_DrawsWithAnOriginZoomOneCameraThenRestoresTheWorldCamera)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 10, 10 });
    RecordingRenderer renderer;
    asge::video::Camera const worldCamera{ .m_X = 300.0f, .m_Y = 150.0f, .m_Zoom = 2.0f };
    renderer.SetCamera( worldCamera );

    auto world = registry.CreateEntity();
    ASSERT_TRUE(world.IsOk());
    ASSERT_TRUE(registry.AddComponent(world.Value(),
        Transform{ .m_WorldCoordinates = {300.0f, 150.0f} }).IsOk()); // inside view once the world camera is applied
    ASSERT_TRUE(registry.AddComponent(world.Value(), Sprite{ .m_Texture = &texture }).IsOk());

    auto screen = registry.CreateEntity();
    ASSERT_TRUE(screen.IsOk());
    ASSERT_TRUE(registry.AddComponent(screen.Value(),
        Transform{ .m_WorldCoordinates = {2.0f, 0.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(screen.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(screen.Value(), RenderInfo{ .m_ScreenSpace = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 2u);
    // World-space item drawn under the world camera...
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_CameraAtDraw.m_X, worldCamera.m_X);
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_CameraAtDraw.m_Zoom, worldCamera.m_Zoom);
    // ...screen-space item drawn under an origin, zoom-1 camera instead.
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_CameraAtDraw.m_X, 0.0f);
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_CameraAtDraw.m_Y, 0.0f);
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_CameraAtDraw.m_Zoom, 1.0f);
    // CameraSystem smooths from GetCamera() next frame -- must not be left on the screen camera.
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_X, worldCamera.m_X);
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_Y, worldCamera.m_Y);
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_Zoom, worldCamera.m_Zoom);
}

// ─── RenderSystem — RenderInfo hierarchy sort inheritance ──────────────────────

TEST(RenderSystemTest, InheritSortFromParent_ChildAdoptsParentsLayer)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 10, 10 });
    RecordingRenderer renderer;

    // Parent carries the layer but isn't itself drawn (no Sprite).
    auto parent = registry.CreateEntity();
    ASSERT_TRUE(parent.IsOk());
    ASSERT_TRUE(registry.AddComponent(parent.Value(), RenderInfo{ .m_Layer = 5 }).IsOk());

    auto child = registry.CreateEntity();
    ASSERT_TRUE(child.IsOk());
    ASSERT_TRUE(registry.AddComponent(child.Value(), Transform{ .m_WorldCoordinates = {1.0f, 0.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(child.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(child.Value(), RenderInfo{ .m_InheritSortFromParent = true }).IsOk());
    AttachChild( registry, parent.Value(), child.Value() );

    auto sibling = registry.CreateEntity(); // own low layer, drawn before the inherited-layer-5 child
    ASSERT_TRUE(sibling.IsOk());
    ASSERT_TRUE(registry.AddComponent(sibling.Value(), Transform{ .m_WorldCoordinates = {2.0f, 0.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(sibling.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(sibling.Value(), RenderInfo{ .m_Layer = 1 }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 2u);
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_DestRect.m_X, 2.0f); // sibling (layer 1) first...
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_DestRect.m_X, 1.0f); // ...child (inherited layer 5) on top
}

TEST(RenderSystemTest, InheritSortFromParent_YSortUsesTheParentsPositionNotTheChildS)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 10, 10 }); // fixed 10-tall, so bottom edge = y + 10
    RecordingRenderer renderer;

    // Parent has a Transform (for its own sort position) but no Sprite --
    // ComputeOwnerSortY falls back to its bare Transform Y (10), not a bottom edge.
    auto parent = registry.CreateEntity();
    ASSERT_TRUE(parent.IsOk());
    ASSERT_TRUE(registry.AddComponent(parent.Value(), Transform{ .m_WorldCoordinates = {0.0f, 10.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(parent.Value(), RenderInfo{ .m_YSort = true }).IsOk());

    // Child sits far below its parent on screen (though still inside the
    // default viewport, so culling doesn't remove it) -- if inheritance
    // mistakenly used the child's own Transform, it would sort after
    // `sibling` instead of before it.
    auto child = registry.CreateEntity();
    ASSERT_TRUE(child.IsOk());
    ASSERT_TRUE(registry.AddComponent(child.Value(), Transform{ .m_WorldCoordinates = {1.0f, 500.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(child.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(child.Value(), RenderInfo{ .m_InheritSortFromParent = true }).IsOk());
    AttachChild( registry, parent.Value(), child.Value() );

    auto sibling = registry.CreateEntity();
    ASSERT_TRUE(sibling.IsOk());
    ASSERT_TRUE(registry.AddComponent(sibling.Value(), Transform{ .m_WorldCoordinates = {2.0f, 50.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(sibling.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(sibling.Value(), RenderInfo{ .m_YSort = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 2u);
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_DestRect.m_X, 1.0f); // child, sorted by its parent's y=10...
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_DestRect.m_X, 2.0f); // ...before the sibling's bottom edge=60
}

TEST(RenderSystemTest, InheritSortFromParent_SiblingsTieBreakByLocalOrder)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 10, 10 });
    RecordingRenderer renderer;

    auto parent = registry.CreateEntity();
    ASSERT_TRUE(parent.IsOk());
    ASSERT_TRUE(registry.AddComponent(parent.Value(), RenderInfo{}).IsOk());

    auto behind = registry.CreateEntity(); // created after `front`, but m_LocalOrder puts it behind
    ASSERT_TRUE(behind.IsOk());
    ASSERT_TRUE(registry.AddComponent(behind.Value(), Transform{ .m_WorldCoordinates = {1.0f, 0.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(behind.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(behind.Value(),
        RenderInfo{ .m_InheritSortFromParent = true, .m_LocalOrder = -1 }).IsOk());

    auto front = registry.CreateEntity();
    ASSERT_TRUE(front.IsOk());
    ASSERT_TRUE(registry.AddComponent(front.Value(), Transform{ .m_WorldCoordinates = {2.0f, 0.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(front.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(front.Value(),
        RenderInfo{ .m_InheritSortFromParent = true, .m_LocalOrder = 0 }).IsOk());

    AttachChild( registry, parent.Value(), behind.Value() );
    AttachChild( registry, parent.Value(), front.Value() );

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 2u);
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_DestRect.m_X, 1.0f); // m_LocalOrder -1 drawn first (behind)...
    EXPECT_FLOAT_EQ(renderer.m_Calls[1].m_DestRect.m_X, 2.0f); // ...m_LocalOrder 0 drawn on top
}

TEST(RenderSystemTest, ScreenSpace_PropagatesToChildrenRegardlessOfInheritSortFromParent)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer; // visible world rect is {0,0,800,600}

    auto parent = registry.CreateEntity();
    ASSERT_TRUE(parent.IsOk());
    ASSERT_TRUE(registry.AddComponent(parent.Value(), RenderInfo{ .m_ScreenSpace = true }).IsOk());

    // Doesn't inherit layer/y-sort, but m_ScreenSpace must still propagate.
    auto child = registry.CreateEntity();
    ASSERT_TRUE(child.IsOk());
    ASSERT_TRUE(registry.AddComponent(child.Value(), Transform{ .m_WorldCoordinates = {5000.0f, 5000.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(child.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(child.Value(), RenderInfo{}).IsOk());
    AttachChild( registry, parent.Value(), child.Value() );

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_EQ(renderer.m_Calls.size(), 1u); // not culled, despite sitting far outside the viewport
}

// ─── RenderSystem — null texture ────────────────────────────────────────────────

TEST(RenderSystemTest, NullTexture_EntitySkipped)
{
    Registry registry;
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = nullptr }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_TRUE(renderer.m_Calls.empty());
}

// ─── RenderSystem — camera-driven culling ───────────────────────────────────────

TEST(RenderSystemTest, Culling_SpriteWithinTheDefaultViewport_IsDrawn)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer; // default camera {0,0,zoom=1}, viewport {0,0,800,600}

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {100.0f, 100.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &texture }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_EQ(renderer.m_Calls.size(), 1u);
}

TEST(RenderSystemTest, Sprite_DefaultTint_NeverTouchesTheTextureColorMod)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {100.0f, 100.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &texture }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_EQ(renderer.m_Calls.size(), 1u);
    EXPECT_TRUE(texture.m_ColorMods.empty());
}

TEST(RenderSystemTest, Sprite_Tint_IsAppliedForTheDrawThenResetToWhite)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {100.0f, 100.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Sprite{ .m_Texture = &texture, .m_Tint = { 255, 128, 64, 100 } }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_EQ(renderer.m_Calls.size(), 1u);
    ASSERT_EQ(texture.m_ColorMods.size(), 2u);
    EXPECT_EQ(texture.m_ColorMods[0].a, 100);
    EXPECT_EQ(texture.m_ColorMods[0].g, 128);
    EXPECT_EQ(texture.m_ColorMods[1].a, 255); // reset, so other users of the shared texture aren't faded
    EXPECT_EQ(texture.m_ColorMods[1].g, 255);
}

TEST(RenderSystemTest, Sprite_DefaultAlphaBlend_NeverTouchesTheTexturesBlendMode)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {100.0f, 100.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &texture }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_TRUE(texture.m_BlendModes.empty());
}

TEST(RenderSystemTest, Sprite_AdditiveBlend_IsAppliedForTheDrawThenRestored)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    texture.SetBlendMode(asge::video::BlendMode::Modulate); // whatever it was before must come back
    texture.m_BlendModes.clear();
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {100.0f, 100.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Sprite{ .m_Texture = &texture, .m_BlendMode = asge::video::BlendMode::Additive }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_EQ(renderer.m_Calls.size(), 1u);
    ASSERT_EQ(texture.m_BlendModes.size(), 2u);
    EXPECT_EQ(texture.m_BlendModes[0], asge::video::BlendMode::Additive);
    EXPECT_EQ(texture.m_BlendModes[1], asge::video::BlendMode::Modulate);
}

TEST(RenderSystemTest, Culling_SpriteFarOutsideTheViewport_IsSkipped)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer; // visible world rect is {0,0,800,600}

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {5000.0f, 5000.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &texture }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_TRUE(renderer.m_Calls.empty());
}

TEST(RenderSystemTest, Culling_SpriteStraddlingTheViewportEdge_IsDrawn)
{
    // Overlap, not full containment, is the bar -- a sprite whose destination
    // rect only partly crosses into view must still be drawn, not clipped
    // away entirely by the cull check itself.
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 64, 64 });
    RecordingRenderer renderer; // visible world rect ends at x=800

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {790.0f, 100.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &texture }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_EQ(renderer.m_Calls.size(), 1u);
}

TEST(RenderSystemTest, Culling_FollowsTheRendererSCurrentCameraNotJustItsDefault)
{
    // Moving the camera away from the origin must shift what counts as
    // "visible" along with it -- culling reads IRenderer::GetCamera() fresh
    // each call rather than assuming an identity camera.
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;
    renderer.SetCamera( asge::video::Camera{ .m_X = 2000.0f, .m_Y = 2000.0f, .m_Zoom = 1.0f } );

    auto nowOffscreen = registry.CreateEntity();
    ASSERT_TRUE(nowOffscreen.IsOk());
    ASSERT_TRUE(registry.AddComponent(nowOffscreen.Value(), Transform{ .m_WorldCoordinates = {0.0f, 0.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(nowOffscreen.Value(), Sprite{ .m_Texture = &texture }).IsOk());

    auto nowOnscreen = registry.CreateEntity();
    ASSERT_TRUE(nowOnscreen.IsOk());
    ASSERT_TRUE(registry.AddComponent(nowOnscreen.Value(), Transform{ .m_WorldCoordinates = {2050.0f, 2050.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(nowOnscreen.Value(), Sprite{ .m_Texture = &texture }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 1u);
    EXPECT_FLOAT_EQ(renderer.m_Calls[0].m_DestRect.m_X, 2050.0f);
}

// ─── RenderSystem — nine-slice ───────────────────────────────────────────────────

TEST(RenderSystemTest, Slice_Unrotated_DrawsNineGridWithShrunkOverlappingMargins)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {10.0f, 20.0f}, .m_WorldScale = {2.0f, 2.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Sprite{ .m_Texture = &texture, .m_Slice = asge::game::components::SliceBorders{ 4.0f, 4.0f, 24.0f, 24.0f } }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_EQ(renderer.m_NineGridCalls, 1);
    EXPECT_TRUE(renderer.m_Calls.empty());
    EXPECT_FLOAT_EQ(renderer.m_LastNineSrc.m_Width, 32.0f);
    EXPECT_FLOAT_EQ(renderer.m_LastNineDst.m_Width, 64.0f);
    EXPECT_FLOAT_EQ(renderer.m_LastNineMargins[0], 4.0f);
    EXPECT_FLOAT_EQ(renderer.m_LastNineMargins[2], 15.5f); // 24+24 > 31 -> scaled by 31/48, 1px center kept
}

TEST(RenderSystemTest, Sprite_WithUIRect_DrawsIntoTheUIRectNotTheTextureSize)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {10.0f, 20.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {200.0f, 100.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Sprite{ .m_Texture = &texture, .m_Slice = asge::game::components::SliceBorders{ 4.0f, 4.0f, 4.0f, 4.0f } }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_EQ(renderer.m_NineGridCalls, 1);
    EXPECT_FLOAT_EQ(renderer.m_LastNineDst.m_Width, 200.0f);
    EXPECT_FLOAT_EQ(renderer.m_LastNineDst.m_Height, 100.0f);
}

TEST(RenderSystemTest, Sprite_OnUIPanel_IsInsetByThePanelMargin)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {10.0f, 20.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {200.0f, 100.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), asge::game::components::UIPanel{ .m_Margin = {8.0f, 4.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &texture }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 1u);
    auto const& dst = renderer.m_Calls[0].m_DestRect;
    EXPECT_FLOAT_EQ(dst.m_X, 18.0f);
    EXPECT_FLOAT_EQ(dst.m_Y, 24.0f);
    EXPECT_FLOAT_EQ(dst.m_Width, 184.0f);
    EXPECT_FLOAT_EQ(dst.m_Height, 92.0f);
}

TEST(RenderSystemTest, Slice_Rotated_FallsBackToPlainAffineDraw)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldRotation = 1.0f }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Sprite{ .m_Texture = &texture, .m_Slice = asge::game::components::SliceBorders{ 4.0f, 4.0f, 4.0f, 4.0f } }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_EQ(renderer.m_NineGridCalls, 0);
    ASSERT_EQ(renderer.m_Calls.size(), 1u);
    EXPECT_TRUE(renderer.m_Calls[0].m_WasAffine);
}

// ─── RenderSystem — Sprite as a widget's background ─────────────────────────────

namespace
{
/** @brief An entity with Transform, a 100x40 UIRect and a Sprite, ready for a widget to be added. */
asge::ecs::Entity AddSpriteWidget( Registry& inRegistry, FakeTexture& inTexture )
{
    auto entity = inRegistry.CreateEntity();
    EXPECT_TRUE(entity.IsOk());
    EXPECT_TRUE(inRegistry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {10.0f, 20.0f} }).IsOk());
    EXPECT_TRUE(inRegistry.AddComponent(entity.Value(), UIRect{ .m_Size = {100.0f, 40.0f} }).IsOk());
    EXPECT_TRUE(inRegistry.AddComponent(entity.Value(), Sprite{ .m_Texture = &inTexture }).IsOk());
    return entity.Value();
}

int CountFilled( RecordingRenderer const& inRenderer )
{
    int n = 0;
    for ( auto const& r : inRenderer.m_RectCalls ) n += r.m_Fill ? 1 : 0;
    return n;
}
}

TEST(RenderSystemTest, SpriteButton_DrawsTheSpriteAndNoFlatFill)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;
    auto const e = AddSpriteWidget( registry, texture );
    ASSERT_TRUE(registry.AddComponent(e, UIButton{}).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_EQ(renderer.m_Calls.size(), 1u);
    EXPECT_TRUE(renderer.m_RectCalls.empty());
}

TEST(RenderSystemTest, SpritePanel_ReplacesTheBackgroundButKeepsTheBorder)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;
    auto const e = AddSpriteWidget( registry, texture );
    ASSERT_TRUE(registry.AddComponent(e, UIPanel{ .m_Border = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_EQ(renderer.m_Calls.size(), 1u);
    ASSERT_EQ(renderer.m_RectCalls.size(), 1u);
    EXPECT_FALSE(renderer.m_RectCalls[0].m_Fill); // the border outline
}

TEST(RenderSystemTest, SpriteCheckbox_KeepsTheCheckMarkUnlessACheckedLookExists)
{
    using asge::game::components::UIState;
    using asge::game::components::UIStateAppearance;
    using asge::game::components::UIStateLook;

    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;
    auto const e = AddSpriteWidget( registry, texture );
    ASSERT_TRUE(registry.AddComponent(e, UICheckbox{ .m_Checked = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);
    EXPECT_EQ(CountFilled( renderer ), 1); // the built-in check mark, no box fill

    UIStateAppearance appearance;
    appearance.m_CheckedLooks[static_cast<std::size_t>( UIState::Normal )] = UIStateLook{};
    ASSERT_TRUE(registry.AddComponent(e, appearance).IsOk());
    renderer.m_RectCalls.clear();

    asge::game::systems::RenderSystem(registry, renderer);
    EXPECT_EQ(CountFilled( renderer ), 0); // the sprite's checked look carries the check
}

TEST(RenderSystemTest, SpriteProgressBar_ReplacesTheBackgroundButKeepsFillAndBorder)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;
    auto const e = AddSpriteWidget( registry, texture );
    asge::game::components::UIProgressBar bar;
    bar.m_CurrValue = bar.m_Max;
    ASSERT_TRUE(registry.AddComponent(e, bar).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_EQ(renderer.m_RectCalls.size(), 2u); // fill + border
    EXPECT_EQ(CountFilled( renderer ), 1);      // only the fill is solid
}

// ─── RenderSystem — rotation ─────────────────────────────────────────────────────

TEST(RenderSystemTest, Rotation_ZeroRotation_UsesThePlainDrawTexturePath)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {100.0f, 100.0f}, .m_WorldRotation = 0.0f }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &texture }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 1u);
    EXPECT_FALSE(renderer.m_Calls[0].m_WasAffine);
}

TEST(RenderSystemTest, Rotation_NonZeroRotationNoSourceRect_RoutesThroughWholeTextureAffineOverload)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {100.0f, 100.0f}, .m_WorldRotation = 3.14159265358979323846f * 0.5f }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &texture }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 1u);
    auto const& call = renderer.m_Calls[0];
    EXPECT_TRUE(call.m_WasAffine);
    EXPECT_FALSE(call.m_AffineHadSourceRect);

    // Dest rect is {100,100,32,32}, center (116,116); a 90-degree turn
    // (clockwise on screen) puts the texture's top-left at what was the
    // dest rect's top-right corner.
    EXPECT_NEAR(call.m_Origin.x(), 132.0f, 1e-2f);
    EXPECT_NEAR(call.m_Origin.y(), 100.0f, 1e-2f);
    EXPECT_NEAR(call.m_Right.x(), 132.0f, 1e-2f);
    EXPECT_NEAR(call.m_Right.y(), 132.0f, 1e-2f);
    EXPECT_NEAR(call.m_Down.x(), 100.0f, 1e-2f);
    EXPECT_NEAR(call.m_Down.y(), 100.0f, 1e-2f);
}

TEST(RenderSystemTest, Rotation_NonZeroRotationWithSourceRect_RoutesThroughSourceRectAffineOverload)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 256, 256 }); // a spritesheet
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {0.0f, 0.0f}, .m_WorldRotation = 0.7f }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Sprite{ .m_Texture = &texture, .m_SourceRect = asge::math::Rect{ 0.0f, 0.0f, 16.0f, 16.0f } }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_Calls.size(), 1u);
    EXPECT_TRUE(renderer.m_Calls[0].m_WasAffine);
    EXPECT_TRUE(renderer.m_Calls[0].m_AffineHadSourceRect); // cropped *and* rotated -- needs the srcRect affine overload
}

// ─── RenderSystem — UIRect / UIButton ────────────────────────────────────────────

TEST(RenderSystemTest, UIRect_DrawnAsAFilledRectSizedFromMSizeScaledByWorldScale)
{
    Registry registry;
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {10.0f, 20.0f}, .m_WorldScale = {2.0f, 3.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {80.0f, 24.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIButton{}).IsOk()); // Draw(UIRect) needs a sibling UIButton for its fill color

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_RectCalls.size(), 1u);
    auto const& call = renderer.m_RectCalls[0];
    EXPECT_TRUE(call.m_Fill);
    EXPECT_FLOAT_EQ(call.m_Rect.m_X, 10.0f);
    EXPECT_FLOAT_EQ(call.m_Rect.m_Y, 20.0f);
    EXPECT_FLOAT_EQ(call.m_Rect.m_Width, 160.0f);  // 80 * 2
    EXPECT_FLOAT_EQ(call.m_Rect.m_Height, 72.0f);  // 24 * 3
}

TEST(RenderSystemTest, UIRect_NoSiblingUIButton_DrawsNothing)
{
    // A UIRect (+ Interactable) with no UIButton is a valid composition --
    // an invisible but still hit-testable zone -- so it must not crash or
    // draw some fallback color.
    Registry registry;
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{}).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_TRUE(renderer.m_RectCalls.empty());
}

TEST(RenderSystemTest, UIRect_NeitherHoveredNorHeld_DrawnWithMColor)
{
    Registry registry;
    RecordingRenderer renderer;
    UIButton button;
    button.m_Colors.m_Color = { 10, 20, 30, 255 };

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), button).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_RectCalls.size(), 1u);
    auto const& color = renderer.m_RectCalls[0].m_Color;
    EXPECT_EQ(color.r, 10);
    EXPECT_EQ(color.g, 20);
    EXPECT_EQ(color.b, 30);
}

TEST(RenderSystemTest, UIRect_Hovered_DrawnWithMHoverColor)
{
    Registry registry;
    RecordingRenderer renderer;
    UIButton button;
    button.m_Colors.m_HoverColor = { 40, 50, 60, 255 };

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), button).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Interactable{ .m_Hovered = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_RectCalls.size(), 1u);
    auto const& color = renderer.m_RectCalls[0].m_Color;
    EXPECT_EQ(color.r, 40);
    EXPECT_EQ(color.g, 50);
    EXPECT_EQ(color.b, 60);
}

TEST(RenderSystemTest, UIRect_HeldAndHovered_PressedColorTakesPriorityOverHoverColor)
{
    Registry registry;
    RecordingRenderer renderer;
    UIButton button;
    button.m_Colors.m_PressedColor = { 70, 80, 90, 255 };

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), button).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Interactable{ .m_Hovered = true, .m_Held = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_RectCalls.size(), 1u);
    auto const& color = renderer.m_RectCalls[0].m_Color;
    EXPECT_EQ(color.r, 70);
    EXPECT_EQ(color.g, 80);
    EXPECT_EQ(color.b, 90);
}

TEST(RenderSystemTest, UIRect_EntityAlsoHasASprite_OnlyTheSpriteIsDrawn)
{
    // ShouldExclude<UIRect> skips an entity that also has a Sprite -- a
    // scene author swapping a placeholder Sprite for a UI widget (or vice
    // versa) shouldn't end up with both drawn on top of each other.
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIButton{}).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_EQ(renderer.m_Calls.size(), 1u);     // the Sprite...
    EXPECT_TRUE(renderer.m_RectCalls.empty());  // ...not the UIRect
}

// ─── RenderSystem — UICheckbox ───────────────────────────────────────────────────

TEST(RenderSystemTest, UICheckbox_Unchecked_DrawsOnlyTheBoxRect)
{
    Registry registry;
    RecordingRenderer renderer;
    UICheckbox checkbox;
    checkbox.m_BoxColors.m_Color = { 10, 20, 30, 255 };
    checkbox.m_Checked = false;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {24.0f, 24.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), checkbox).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_RectCalls.size(), 1u); // the box only -- no check mark
    auto const& box = renderer.m_RectCalls[0];
    EXPECT_TRUE(box.m_Fill);
    EXPECT_EQ(box.m_Color.r, 10);
    EXPECT_EQ(box.m_Color.g, 20);
    EXPECT_EQ(box.m_Color.b, 30);
}

TEST(RenderSystemTest, UICheckbox_Checked_DrawsBoxThenAnInsetCheckMarkRect)
{
    Registry registry;
    RecordingRenderer renderer;
    UICheckbox checkbox;
    checkbox.m_CheckColor = { 1, 2, 3, 255 };
    checkbox.m_Checked = true;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {100.0f, 50.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {24.0f, 24.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), checkbox).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_RectCalls.size(), 2u); // box, then the check mark on top
    auto const& mark = renderer.m_RectCalls[1];
    EXPECT_TRUE(mark.m_Fill);
    EXPECT_EQ(mark.m_Color.r, 1);
    EXPECT_EQ(mark.m_Color.g, 2);
    EXPECT_EQ(mark.m_Color.b, 3);
    // Inset 15% of the 24x24 box on each side -- a 3.6px margin, 16.8x16.8 mark.
    EXPECT_FLOAT_EQ(mark.m_Rect.m_X, 103.6f);
    EXPECT_FLOAT_EQ(mark.m_Rect.m_Y, 53.6f);
    EXPECT_FLOAT_EQ(mark.m_Rect.m_Width, 16.8f);
    EXPECT_FLOAT_EQ(mark.m_Rect.m_Height, 16.8f);
}

TEST(RenderSystemTest, UICheckbox_HeldAndHovered_BoxUsesPressedColorLikeUIButton)
{
    // PickStateColor is shared with UIButton (see RenderSystem.cpp) --
    // regression coverage for UICheckbox actually being wired into the
    // UIWidgets dispatch tuple Draw(UIRect) walks, not just having its own
    // Draw() overload defined but never called.
    Registry registry;
    RecordingRenderer renderer;
    UICheckbox checkbox;
    checkbox.m_BoxColors.m_PressedColor = { 70, 80, 90, 255 };

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {24.0f, 24.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), checkbox).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Interactable{ .m_Hovered = true, .m_Held = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_FALSE(renderer.m_RectCalls.empty());
    auto const& box = renderer.m_RectCalls[0];
    EXPECT_EQ(box.m_Color.r, 70);
    EXPECT_EQ(box.m_Color.g, 80);
    EXPECT_EQ(box.m_Color.b, 90);
}

// ─── RenderSystem — UISlider ─────────────────────────────────────────────────────

TEST(RenderSystemTest, UISlider_DrawsFilledTrackEmptyTrackAndThumbCircle)
{
    Registry registry;
    RecordingRenderer renderer;
    UISlider slider;
    slider.m_Value = 0.25f; // a quarter of 0..1
    slider.m_TrackColor = { 5, 6, 7, 255 };
    slider.m_ThumbColor.m_Color = { 40, 50, 60, 255 };

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {100.0f, 50.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {200.0f, 20.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), slider).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    // Bar inset 30% of the 20px height top and bottom -- 8px tall, at y = 56.
    ASSERT_EQ(renderer.m_RectCalls.size(), 2u);
    auto const& filled = renderer.m_RectCalls[0];
    EXPECT_TRUE(filled.m_Fill);
    EXPECT_EQ(filled.m_Color.r, 5);
    EXPECT_FLOAT_EQ(filled.m_Rect.m_X, 100.0f);
    EXPECT_FLOAT_EQ(filled.m_Rect.m_Y, 56.0f);
    EXPECT_FLOAT_EQ(filled.m_Rect.m_Width, 50.0f);
    EXPECT_FLOAT_EQ(filled.m_Rect.m_Height, 8.0f);

    auto const& empty = renderer.m_RectCalls[1];
    EXPECT_FALSE(empty.m_Fill);
    EXPECT_FLOAT_EQ(empty.m_Rect.m_X, 150.0f);
    EXPECT_FLOAT_EQ(empty.m_Rect.m_Width, 150.0f);

    ASSERT_EQ(renderer.m_CircleCalls.size(), 1u);
    auto const& thumb = renderer.m_CircleCalls[0];
    EXPECT_TRUE(thumb.m_Fill);
    EXPECT_EQ(thumb.m_Center.x(), 150);
    EXPECT_EQ(thumb.m_Center.y(), 60); // vertically centered in the rect
    EXPECT_EQ(thumb.m_Radius, 10);
    EXPECT_EQ(thumb.m_Color.r, 40);
}

TEST(RenderSystemTest, UISlider_HeldAndHovered_ThumbUsesPressedColor)
{
    Registry registry;
    RecordingRenderer renderer;
    UISlider slider;
    slider.m_ThumbColor.m_PressedColor = { 70, 80, 90, 255 };

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {200.0f, 20.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), slider).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Interactable{ .m_Hovered = true, .m_Held = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_CircleCalls.size(), 1u);
    EXPECT_EQ(renderer.m_CircleCalls[0].m_Color.r, 70);
}

// ─── RenderSystem — UIPanel ──────────────────────────────────────────────────────

TEST(RenderSystemTest, UIPanel_WithBorder_DrawsFilledBackgroundThenOutlineOfFullRect)
{
    Registry registry;
    RecordingRenderer renderer;
    UIPanel panel;
    panel.m_Background = { 10, 20, 30, 255 };
    panel.m_BorderColor = { 200, 210, 220, 255 };
    panel.m_Margin = { 5.0f, 8.0f };
    panel.m_Border = true;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {100.0f, 50.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {200.0f, 100.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), panel).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_RectCalls.size(), 2u);
    auto const& background = renderer.m_RectCalls[0];
    EXPECT_TRUE(background.m_Fill);
    EXPECT_EQ(background.m_Color.r, 10);
    EXPECT_FLOAT_EQ(background.m_Rect.m_X, 105.0f);
    EXPECT_FLOAT_EQ(background.m_Rect.m_Y, 58.0f);
    EXPECT_FLOAT_EQ(background.m_Rect.m_Width, 190.0f);
    EXPECT_FLOAT_EQ(background.m_Rect.m_Height, 84.0f);

    auto const& border = renderer.m_RectCalls[1];
    EXPECT_FALSE(border.m_Fill);
    EXPECT_EQ(border.m_Color.r, 200);
    EXPECT_FLOAT_EQ(border.m_Rect.m_X, 100.0f);
    EXPECT_FLOAT_EQ(border.m_Rect.m_Y, 50.0f);
    EXPECT_FLOAT_EQ(border.m_Rect.m_Width, 200.0f);
    EXPECT_FLOAT_EQ(border.m_Rect.m_Height, 100.0f);
}

TEST(RenderSystemTest, UIPanel_WithoutBorder_DrawsOnlyTheBackground)
{
    Registry registry;
    RecordingRenderer renderer;
    UIPanel panel;
    panel.m_Border = false;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {200.0f, 100.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), panel).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_RectCalls.size(), 1u);
    EXPECT_TRUE(renderer.m_RectCalls[0].m_Fill);
}

// ─── RenderSystem — UIHitList ───────────────────────────────────────────────────

TEST(RenderSystemTest, UIHitList_ResourceNotSet_RenderSystemDoesNotCrashOrCreateIt)
{
    Registry registry;
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Interactable{}).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_FALSE(registry.GetResource<UIHitList>().IsOk());
}

TEST(RenderSystemTest, UIHitList_UIRectAndEnabledInteractable_GetsOneEntrySizedFromMSize)
{
    // No UIButton needed -- hit-testing only cares about UIRect (footprint)
    // and Interactable (opt-in), not what's actually drawn.
    Registry registry;
    RecordingRenderer renderer;
    registry.SetResource( UIHitList{} );

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {10.0f, 20.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {80.0f, 24.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Interactable{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), RenderInfo{ .m_ScreenSpace = true }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    auto hitList = registry.GetResource<UIHitList>();
    ASSERT_TRUE(hitList.IsOk());
    ASSERT_EQ(hitList.Value().get().m_Entries.size(), 1u);
    auto const& hit = hitList.Value().get().m_Entries[0];
    EXPECT_EQ(hit.m_Entity, entity.Value());
    EXPECT_TRUE(hit.m_ScreenSpace);
    EXPECT_FLOAT_EQ(hit.m_Rect.m_X, 10.0f);
    EXPECT_FLOAT_EQ(hit.m_Rect.m_Y, 20.0f);
    EXPECT_FLOAT_EQ(hit.m_Rect.m_Width, 80.0f);
    EXPECT_FLOAT_EQ(hit.m_Rect.m_Height, 24.0f);
}

TEST(RenderSystemTest, UIHitList_ButtonAlsoCarryingASprite_StillGetsAHitEntry)
{
    // Even though ShouldExclude<UIRect> means only the Sprite is drawn (see
    // the UIRect_EntityAlsoHasASprite_OnlyTheSpriteIsDrawn test above), the
    // entity is still clickable -- CollectHitList keys off owning a UIRect
    // + enabled Interactable, not off which DrawItem got produced.
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 32, 32 });
    RecordingRenderer renderer;
    registry.SetResource( UIHitList{} );

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {32.0f, 32.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Interactable{}).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    auto hitList = registry.GetResource<UIHitList>();
    ASSERT_TRUE(hitList.IsOk());
    ASSERT_EQ(hitList.Value().get().m_Entries.size(), 1u);
    EXPECT_EQ(hitList.Value().get().m_Entries[0].m_Entity, entity.Value());
}

TEST(RenderSystemTest, UIHitList_EntityWithNoInteractable_NeverAddsAHitEntry)
{
    Registry registry;
    RecordingRenderer renderer;
    registry.SetResource( UIHitList{} );

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{}).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_TRUE(registry.GetResource<UIHitList>().Value().get().m_Entries.empty());
}

TEST(RenderSystemTest, UIHitList_DisabledInteractable_NeverAddsAHitEntry)
{
    Registry registry;
    RecordingRenderer renderer;
    registry.SetResource( UIHitList{} );

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Interactable{ .m_Enabled = false }).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_TRUE(registry.GetResource<UIHitList>().Value().get().m_Entries.empty());
}

TEST(RenderSystemTest, UIHitList_RebuiltEveryCall_StalePreviousFrameEntriesDoNotLinger)
{
    Registry registry;
    RecordingRenderer renderer;
    registry.SetResource( UIHitList{} );

    auto first = registry.CreateEntity();
    ASSERT_TRUE(first.IsOk());
    ASSERT_TRUE(registry.AddComponent(first.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(first.Value(), UIRect{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(first.Value(), Interactable{}).IsOk());
    asge::game::systems::RenderSystem(registry, renderer);
    ASSERT_EQ(registry.GetResource<UIHitList>().Value().get().m_Entries.size(), 1u);

    // `first` no longer has a Transform, so it drops out of Collect<UIRect>
    // entirely -- its stale entry from the call above must not survive.
    ASSERT_TRUE(registry.RemoveComponent<Transform>( first.Value() ).IsOk());
    asge::game::systems::RenderSystem(registry, renderer);

    EXPECT_TRUE(registry.GetResource<UIHitList>().Value().get().m_Entries.empty());
}

// ─── RenderSystem — UILabel text alignment ───────────────────────────────────────

namespace
{
// Ahem.ttf (tests/support/fonts/, see NOTICE.md): a real TTF is needed for
// a real Font::Load bake (see FontTests.cpp's own doc comment). Font::Measure
// itself has its own coverage in FontTests.cpp -- these tests just need it
// to compute the expected pen position, the same way Draw(UILabel) does.
std::filesystem::path AhemPath()
{
    return std::filesystem::path(ASGE_TEST_FONTS_DIR) / "Ahem.ttf";
}
}

TEST(RenderSystemTest, UILabel_LeftAlign_DrawnAtRectsLeftEdge)
{
    Registry registry;
    RecordingRenderer renderer;

    auto fontResult = asge::media::Font::Load( AhemPath(), 20 );
    ASSERT_TRUE(fontResult.IsOk());
    asge::media::Font font = std::move(fontResult).Value();
    FakeTexture atlasTexture( asge::math::Int2{ 8, 8 } );

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {100.0f, 50.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {200.0f, 40.0f} }).IsOk());

    UILabel label;
    label.m_AutoSize = false; // a fixed-size rect, as CreateLabel gives any label with an explicit LabelDesc::m_Size
    label.m_Text = "Hi";
    label.m_Align = asge::str::TextAlign::Left;
    label.m_Font = &font;
    label.m_Texture = &atlasTexture;
    ASSERT_TRUE(registry.AddComponent(entity.Value(), label).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_StringCalls.size(), 1u);
    EXPECT_EQ(renderer.m_StringCalls[0].m_Text, "Hi");
    EXPECT_FLOAT_EQ(renderer.m_StringCalls[0].m_Position.x(), 100.0f); // rect's left edge, untouched
}

TEST(RenderSystemTest, UILabel_MultiLineText_EachLineDrawnOneLineHeightApart_AndAlignedOnItsOwn)
{
    Registry registry;
    RecordingRenderer renderer;

    auto fontResult = asge::media::Font::Load( AhemPath(), 20 );
    ASSERT_TRUE(fontResult.IsOk());
    asge::media::Font font = std::move(fontResult).Value();
    FakeTexture atlasTexture( asge::math::Int2{ 8, 8 } );

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {0.0f, 0.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {200.0f, 100.0f} }).IsOk());

    UILabel label;
    label.m_AutoSize = false;
    label.m_Text = "Hi\nWorld";
    label.m_Align = asge::str::TextAlign::Right;
    label.m_VerticalAlign = asge::game::components::VerticalAlign::Top;
    label.m_Font = &font;
    label.m_Texture = &atlasTexture;
    ASSERT_TRUE(registry.AddComponent(entity.Value(), label).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_StringCalls.size(), 2u);
    EXPECT_EQ(renderer.m_StringCalls[0].m_Text, "Hi");
    EXPECT_EQ(renderer.m_StringCalls[1].m_Text, "World");
    EXPECT_FLOAT_EQ(renderer.m_StringCalls[0].m_Position.x(), 200.0f - 2 * 20.0f);
    EXPECT_FLOAT_EQ(renderer.m_StringCalls[1].m_Position.x(), 200.0f - 5 * 20.0f);
    EXPECT_FLOAT_EQ(renderer.m_StringCalls[1].m_Position.y() - renderer.m_StringCalls[0].m_Position.y(),
                    static_cast<float>(font.GetLineHeight()));
}

TEST(RenderSystemTest, UILabel_WordWrap_BreaksTextToTheRectsWidth)
{
    Registry registry;
    RecordingRenderer renderer;

    auto fontResult = asge::media::Font::Load( AhemPath(), 20 );
    ASSERT_TRUE(fontResult.IsOk());
    asge::media::Font font = std::move(fontResult).Value();
    FakeTexture atlasTexture( asge::math::Int2{ 8, 8 } );

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {0.0f, 0.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {80.0f, 100.0f} }).IsOk());

    UILabel label;
    label.m_AutoSize = false;
    label.m_WordWrap = true;
    label.m_Text = "ab cd";
    label.m_Font = &font;
    label.m_Texture = &atlasTexture;
    ASSERT_TRUE(registry.AddComponent(entity.Value(), label).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_StringCalls.size(), 2u); // 80px fits 4 glyphs, "ab cd" needs 5
    EXPECT_EQ(renderer.m_StringCalls[0].m_Text, "ab");
    EXPECT_EQ(renderer.m_StringCalls[1].m_Text, "cd");
}

TEST(RenderSystemTest, UILabel_CenterAlign_DrawnHalfwayIntoTheRectsSlack)
{
    // Regression test: RenderSystem.cpp previously ran inLabel.m_Text
    // through str::Justify(text, align, inItem.m_DstRect.m_Width) -- a
    // *character-count* padder, not a pixel one, so passing a pixel width
    // (e.g. 200.0f) as the target character count padded in far more space
    // glyphs than intended and pushed the text well past the button.
    Registry registry;
    RecordingRenderer renderer;

    auto fontResult = asge::media::Font::Load( AhemPath(), 20 );
    ASSERT_TRUE(fontResult.IsOk());
    asge::media::Font font = std::move(fontResult).Value();
    FakeTexture atlasTexture( asge::math::Int2{ 8, 8 } );

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {100.0f, 50.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {200.0f, 40.0f} }).IsOk());

    UILabel label;
    label.m_AutoSize = false; // a fixed-size rect, as CreateLabel gives any label with an explicit LabelDesc::m_Size
    label.m_Text = "Hi";
    label.m_Align = asge::str::TextAlign::Center;
    label.m_Font = &font;
    label.m_Texture = &atlasTexture;
    ASSERT_TRUE(registry.AddComponent(entity.Value(), label).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_StringCalls.size(), 1u);
    EXPECT_EQ(renderer.m_StringCalls[0].m_Text, "Hi"); // unpadded -- not str::Justify's space-padded string
    float const textWidth = font.Measure( "Hi" ).x();
    float const expectedX = 100.0f + ( 200.0f - textWidth ) * 0.5f;
    EXPECT_NEAR(renderer.m_StringCalls[0].m_Position.x(), expectedX, 0.01f);
}

TEST(RenderSystemTest, UILabel_RightAlign_DrawnAtRectsRightEdgeMinusTextWidth)
{
    Registry registry;
    RecordingRenderer renderer;

    auto fontResult = asge::media::Font::Load( AhemPath(), 20 );
    ASSERT_TRUE(fontResult.IsOk());
    asge::media::Font font = std::move(fontResult).Value();
    FakeTexture atlasTexture( asge::math::Int2{ 8, 8 } );

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {100.0f, 50.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {200.0f, 40.0f} }).IsOk());

    UILabel label;
    label.m_AutoSize = false; // a fixed-size rect, as CreateLabel gives any label with an explicit LabelDesc::m_Size
    label.m_Text = "Hi";
    label.m_Align = asge::str::TextAlign::Right;
    label.m_Font = &font;
    label.m_Texture = &atlasTexture;
    ASSERT_TRUE(registry.AddComponent(entity.Value(), label).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_StringCalls.size(), 1u);
    float const textWidth = font.Measure( "Hi" ).x();
    float const expectedX = 100.0f + ( 200.0f - textWidth );
    EXPECT_NEAR(renderer.m_StringCalls[0].m_Position.x(), expectedX, 0.01f);
}

TEST(RenderSystemTest, UILabel_TopVerticalAlign_DrawnAtRectsTopEdge)
{
    Registry registry;
    RecordingRenderer renderer;

    auto fontResult = asge::media::Font::Load( AhemPath(), 20 );
    ASSERT_TRUE(fontResult.IsOk());
    asge::media::Font font = std::move(fontResult).Value();
    FakeTexture atlasTexture( asge::math::Int2{ 8, 8 } );

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {100.0f, 50.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {200.0f, 40.0f} }).IsOk());

    UILabel label;
    label.m_AutoSize = false; // a fixed-size rect, as CreateLabel gives any label with an explicit LabelDesc::m_Size
    label.m_Text = "Hi";
    label.m_VerticalAlign = VerticalAlign::Top;
    label.m_Font = &font;
    label.m_Texture = &atlasTexture;
    ASSERT_TRUE(registry.AddComponent(entity.Value(), label).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_StringCalls.size(), 1u);
    // Baseline sits GetAscent() below the rect's top edge -- DrawString's
    // position is the baseline, not a bounding-box corner (see Draw(UILabel)).
    EXPECT_FLOAT_EQ(renderer.m_StringCalls[0].m_Position.y(), 50.0f + static_cast<float>(font.GetAscent()));
}

TEST(RenderSystemTest, UILabel_CenterVerticalAlign_DrawnHalfwayIntoTheRectsVerticalSlack)
{
    Registry registry;
    RecordingRenderer renderer;

    auto fontResult = asge::media::Font::Load( AhemPath(), 20 );
    ASSERT_TRUE(fontResult.IsOk());
    asge::media::Font font = std::move(fontResult).Value();
    FakeTexture atlasTexture( asge::math::Int2{ 8, 8 } );

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {100.0f, 50.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {200.0f, 40.0f} }).IsOk());

    UILabel label;
    label.m_AutoSize = false; // a fixed-size rect, as CreateLabel gives any label with an explicit LabelDesc::m_Size
    label.m_Text = "Hi";
    label.m_VerticalAlign = VerticalAlign::Center; // also UILabel's own struct default
    label.m_Font = &font;
    label.m_Texture = &atlasTexture;
    ASSERT_TRUE(registry.AddComponent(entity.Value(), label).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_StringCalls.size(), 1u);
    float const textHeight = font.Measure( "Hi" ).y();
    float const expectedY = 50.0f + ( 40.0f - textHeight ) * 0.5f + static_cast<float>(font.GetAscent());
    EXPECT_NEAR(renderer.m_StringCalls[0].m_Position.y(), expectedY, 0.01f);
}

TEST(RenderSystemTest, UILabel_BottomVerticalAlign_DrawnAtRectsBottomEdgeMinusTextHeight)
{
    Registry registry;
    RecordingRenderer renderer;

    auto fontResult = asge::media::Font::Load( AhemPath(), 20 );
    ASSERT_TRUE(fontResult.IsOk());
    asge::media::Font font = std::move(fontResult).Value();
    FakeTexture atlasTexture( asge::math::Int2{ 8, 8 } );

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {100.0f, 50.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {200.0f, 40.0f} }).IsOk());

    UILabel label;
    label.m_AutoSize = false; // a fixed-size rect, as CreateLabel gives any label with an explicit LabelDesc::m_Size
    label.m_Text = "Hi";
    label.m_VerticalAlign = VerticalAlign::Bottom;
    label.m_Font = &font;
    label.m_Texture = &atlasTexture;
    ASSERT_TRUE(registry.AddComponent(entity.Value(), label).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_StringCalls.size(), 1u);
    float const textHeight = font.Measure( "Hi" ).y();
    float const expectedY = 50.0f + ( 40.0f - textHeight ) + static_cast<float>(font.GetAscent());
    EXPECT_NEAR(renderer.m_StringCalls[0].m_Position.y(), expectedY, 0.01f);
}

TEST(RenderSystemTest, UILabel_TextLongerThanItsRect_OverflowsRatherThanBeingClipped)
{
    // Current, documented limitation (see Draw(UILabel)'s doc comment):
    // there's no clipping yet, so a label wider than its UIRect just draws
    // past its edges instead of being cut off at them.
    Registry registry;
    RecordingRenderer renderer;

    auto fontResult = asge::media::Font::Load( AhemPath(), 20 );
    ASSERT_TRUE(fontResult.IsOk());
    asge::media::Font font = std::move(fontResult).Value();
    FakeTexture atlasTexture( asge::math::Int2{ 8, 8 } );

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {100.0f, 50.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), UIRect{ .m_Size = {10.0f, 40.0f} }).IsOk()); // far narrower than the text

    UILabel label;
    label.m_AutoSize = false; // a fixed-size rect, as CreateLabel gives any label with an explicit LabelDesc::m_Size
    label.m_Text = "Way too long for this rect";
    label.m_Align = asge::str::TextAlign::Left;
    label.m_Font = &font;
    label.m_Texture = &atlasTexture;
    ASSERT_TRUE(registry.AddComponent(entity.Value(), label).IsOk());

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_StringCalls.size(), 1u);
    EXPECT_EQ(renderer.m_StringCalls[0].m_Text, "Way too long for this rect"); // drawn whole, not truncated
    EXPECT_FLOAT_EQ(renderer.m_StringCalls[0].m_Position.x(), 100.0f); // still starts at the rect's left edge
}

// ─── RenderSystem — UILabel auto-size ────────────────────────────────────────────

namespace
{
/** @brief A 200x40 rect carrying a resolved "Hi" label -- the rect deliberately doesn't match the text so a resize is visible. */
asge::ecs::Entity AddResolvedLabel(
    Registry& inRegistry, asge::media::Font& inFont, FakeTexture& inAtlas, bool inAutoSize )
{
    auto entity = inRegistry.CreateEntity();
    EXPECT_TRUE(entity.IsOk());
    EXPECT_TRUE(inRegistry.AddComponent(entity.Value(),
        Transform{ .m_WorldCoordinates = {100.0f, 50.0f} }).IsOk());
    EXPECT_TRUE(inRegistry.AddComponent(entity.Value(), UIRect{ .m_Size = {200.0f, 40.0f} }).IsOk());

    UILabel label;
    label.m_AutoSize = inAutoSize;
    label.m_Text = "Hi";
    label.m_Font = &inFont;
    label.m_Texture = &inAtlas;
    EXPECT_TRUE(inRegistry.AddComponent(entity.Value(), label).IsOk());
    return entity.Value();
}
}

TEST(RenderSystemTest, UILabel_AutoSized_RectTracksTheMeasuredTextSize)
{
    Registry registry;
    RecordingRenderer renderer;
    auto fontResult = asge::media::Font::Load( AhemPath(), 20 );
    ASSERT_TRUE(fontResult.IsOk());
    asge::media::Font font = std::move(fontResult).Value();
    FakeTexture atlasTexture( asge::math::Int2{ 8, 8 } );
    auto const entity = AddResolvedLabel( registry, font, atlasTexture, true );

    asge::game::systems::RenderSystem(registry, renderer);

    auto const size = registry.GetComponent<UIRect>(entity).Value().get().m_Size;
    EXPECT_FLOAT_EQ(size.x(), font.Measure( "Hi" ).x());
    EXPECT_FLOAT_EQ(size.y(), font.Measure( "Hi" ).y());
}

TEST(RenderSystemTest, UILabel_AutoSized_RectFollowsALaterTextChange)
{
    Registry registry;
    RecordingRenderer renderer;
    auto fontResult = asge::media::Font::Load( AhemPath(), 20 );
    ASSERT_TRUE(fontResult.IsOk());
    asge::media::Font font = std::move(fontResult).Value();
    FakeTexture atlasTexture( asge::math::Int2{ 8, 8 } );
    auto const entity = AddResolvedLabel( registry, font, atlasTexture, true );

    asge::game::systems::RenderSystem(registry, renderer);
    registry.GetComponent<UILabel>(entity).Value().get().m_Text = "Hello there";
    asge::game::systems::RenderSystem(registry, renderer);

    auto const size = registry.GetComponent<UIRect>(entity).Value().get().m_Size;
    EXPECT_FLOAT_EQ(size.x(), font.Measure( "Hello there" ).x());
}

TEST(RenderSystemTest, UILabel_AutoSizedButFontNotResolvedYet_LeavesTheRectAlone)
{
    Registry registry;
    RecordingRenderer renderer;
    auto fontResult = asge::media::Font::Load( AhemPath(), 20 );
    ASSERT_TRUE(fontResult.IsOk());
    asge::media::Font font = std::move(fontResult).Value();
    FakeTexture atlasTexture( asge::math::Int2{ 8, 8 } );
    auto const entity = AddResolvedLabel( registry, font, atlasTexture, true );
    registry.GetComponent<UILabel>(entity).Value().get().m_Font = nullptr; // not resolved yet

    asge::game::systems::RenderSystem(registry, renderer);

    auto const size = registry.GetComponent<UIRect>(entity).Value().get().m_Size;
    EXPECT_FLOAT_EQ(size.x(), 200.0f);
    EXPECT_FLOAT_EQ(size.y(), 40.0f);
}

TEST(RenderSystemTest, UILabel_NotAutoSized_RectIsNeverOverwritten)
{
    Registry registry;
    RecordingRenderer renderer;
    auto fontResult = asge::media::Font::Load( AhemPath(), 20 );
    ASSERT_TRUE(fontResult.IsOk());
    asge::media::Font font = std::move(fontResult).Value();
    FakeTexture atlasTexture( asge::math::Int2{ 8, 8 } );
    auto const entity = AddResolvedLabel( registry, font, atlasTexture, false );

    asge::game::systems::RenderSystem(registry, renderer);

    auto const size = registry.GetComponent<UIRect>(entity).Value().get().m_Size;
    EXPECT_FLOAT_EQ(size.x(), 200.0f);
    EXPECT_FLOAT_EQ(size.y(), 40.0f);
}

TEST(RenderSystemTest, UILabel_AutoSizedCenterAligned_HasNoSlackSoItSitsAtTheRectOrigin)
{
    // The rect *is* the text's own size, so an alignment offset within it is
    // zero -- alignment only means something for a fixed-size label.
    Registry registry;
    RecordingRenderer renderer;
    auto fontResult = asge::media::Font::Load( AhemPath(), 20 );
    ASSERT_TRUE(fontResult.IsOk());
    asge::media::Font font = std::move(fontResult).Value();
    FakeTexture atlasTexture( asge::math::Int2{ 8, 8 } );
    auto const entity = AddResolvedLabel( registry, font, atlasTexture, true );
    registry.GetComponent<UILabel>(entity).Value().get().m_Align = asge::str::TextAlign::Center;

    asge::game::systems::RenderSystem(registry, renderer);

    ASSERT_EQ(renderer.m_StringCalls.size(), 1u);
    EXPECT_FLOAT_EQ(renderer.m_StringCalls[0].m_Position.x(), 100.0f);
}

// ─── CameraSystem ────────────────────────────────────────────────────────────────

TEST(CameraSystemTest, NoActiveCameraResourceSet_LeavesTheRendererSCameraUntouched)
{
    Registry registry;
    RecordingRenderer renderer;

    asge::game::systems::CameraSystem(registry, renderer, 1.0f / 60.0f);

    EXPECT_FLOAT_EQ(renderer.GetCamera().m_X, 0.0f);
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_Y, 0.0f);
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_Zoom, 1.0f);
}

TEST(CameraSystemTest, ActiveCameraPointsAtEntityNull_LeavesTheRendererSCameraUntouched)
{
    Registry registry;
    RecordingRenderer renderer;
    registry.SetResource( ActiveCamera{} ); // default-constructed m_Entity is Entity::Null()

    asge::game::systems::CameraSystem(registry, renderer, 1.0f / 60.0f);

    EXPECT_FLOAT_EQ(renderer.GetCamera().m_X, 0.0f);
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_Y, 0.0f);
}

TEST(CameraSystemTest, ActiveCameraEntityMissingCameraComponent_LeavesTheRendererSCameraUntouched)
{
    Registry registry;
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {500.0f, 500.0f} }).IsOk());
    registry.SetResource( ActiveCamera{ entity.Value() } );

    asge::game::systems::CameraSystem(registry, renderer, 1.0f / 60.0f);

    EXPECT_FLOAT_EQ(renderer.GetCamera().m_X, 0.0f);
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_Y, 0.0f);
}

TEST(CameraSystemTest, ActiveCameraEntityMissingTransform_LeavesTheRendererSCameraUntouched)
{
    Registry registry;
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Camera{ .m_Zoom = 2.0f }).IsOk());
    registry.SetResource( ActiveCamera{ entity.Value() } );

    asge::game::systems::CameraSystem(registry, renderer, 1.0f / 60.0f);

    EXPECT_FLOAT_EQ(renderer.GetCamera().m_Zoom, 1.0f); // still the default -- never touched
}

TEST(CameraSystemTest, ZeroSmoothing_SnapsStraightToTheTargetEntityCenteredInTheViewport)
{
    Registry registry;
    RecordingRenderer renderer; // default viewport {0,0,800,600}

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {500.0f, 300.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Camera{ .m_Zoom = 1.0f, .m_Smoothing = 0.0f }).IsOk());
    registry.SetResource( ActiveCamera{ entity.Value() } );

    asge::game::systems::CameraSystem(registry, renderer, 1.0f / 60.0f);

    // Centered: entity position minus half the viewport, at zoom 1.
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_X, 100.0f);  // 500 - 800/2
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_Y, 0.0f);    // 300 - 600/2
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_Zoom, 1.0f);
}

TEST(CameraSystemTest, ZeroSmoothing_ZoomNarrowsHowMuchViewportIsSubtracted)
{
    Registry registry;
    RecordingRenderer renderer; // default viewport {0,0,800,600}

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {500.0f, 300.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Camera{ .m_Zoom = 2.0f, .m_Smoothing = 0.0f }).IsOk());
    registry.SetResource( ActiveCamera{ entity.Value() } );

    asge::game::systems::CameraSystem(registry, renderer, 1.0f / 60.0f);

    EXPECT_FLOAT_EQ(renderer.GetCamera().m_X, 300.0f); // 500 - 800/(2*2)
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_Y, 150.0f); // 300 - 600/(2*2)
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_Zoom, 2.0f);
}

TEST(CameraSystemTest, ZeroSmoothing_EntityWithResolvedSprite_CentersOnTheSpritesVisualMidpointNotTransformCorner)
{
    Registry registry;
    FakeTexture texture(asge::math::Int2{ 100, 60 });
    RecordingRenderer renderer; // default viewport {0,0,800,600}

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    // Transform::m_WorldCoordinates is the sprite's dest-rect top-left
    // (SpriteGetDstRect), not its middle -- dest rect is {500,300,100,60},
    // so the visual center is (550,330), not the raw (500,300) Transform point.
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {500.0f, 300.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &texture }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Camera{ .m_Zoom = 1.0f, .m_Smoothing = 0.0f }).IsOk());
    registry.SetResource( ActiveCamera{ entity.Value() } );

    asge::game::systems::CameraSystem(registry, renderer, 1.0f / 60.0f);

    EXPECT_FLOAT_EQ(renderer.GetCamera().m_X, 150.0f); // 550 - 800/2
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_Y, 30.0f);  // 330 - 600/2
}

TEST(CameraSystemTest, ZeroSmoothing_EntityWithUnresolvedSprite_FallsBackToTheRawTransformPoint)
{
    Registry registry;
    RecordingRenderer renderer; // default viewport {0,0,800,600}

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    // Sprite present but m_Texture is still null (not yet resolved) --
    // SpriteGetDstRect returns nullopt, so this must fall back to the raw
    // Transform point exactly like an entity with no Sprite at all.
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {500.0f, 300.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Sprite{ .m_Texture = nullptr }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Camera{ .m_Zoom = 1.0f, .m_Smoothing = 0.0f }).IsOk());
    registry.SetResource( ActiveCamera{ entity.Value() } );

    asge::game::systems::CameraSystem(registry, renderer, 1.0f / 60.0f);

    EXPECT_FLOAT_EQ(renderer.GetCamera().m_X, 100.0f); // 500 - 800/2
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_Y, 0.0f);   // 300 - 600/2
}

TEST(CameraSystemTest, PositiveSmoothing_EasesPartwayTowardTheTargetInsteadOfSnapping)
{
    Registry registry;
    RecordingRenderer renderer; // default viewport {0,0,800,600}
    renderer.SetCamera( asge::video::Camera{ .m_X = 0.0f, .m_Y = 0.0f, .m_Zoom = 1.0f } );

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    // Target center: 500 - 800/2 = 100 on X, 300 - 600/2 = 0 on Y.
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {500.0f, 300.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Camera{ .m_Zoom = 1.0f, .m_Smoothing = 4.0f }).IsOk());
    registry.SetResource( ActiveCamera{ entity.Value() } );

    float const dt = 1.0f / 60.0f;
    asge::game::systems::CameraSystem(registry, renderer, dt);

    float const k = 1.0f - std::exp( -4.0f * dt );
    EXPECT_FLOAT_EQ(renderer.GetCamera().m_X, 0.0f + (100.0f - 0.0f) * k);
    EXPECT_GT(renderer.GetCamera().m_X, 0.0f);   // moved toward the target...
    EXPECT_LT(renderer.GetCamera().m_X, 100.0f); // ...but hasn't snapped all the way there
}

TEST(CameraSystemTest, PositiveSmoothing_RepeatedTicksConvergeOnTheTarget)
{
    Registry registry;
    RecordingRenderer renderer;

    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{ .m_WorldCoordinates = {500.0f, 300.0f} }).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Camera{ .m_Zoom = 1.0f, .m_Smoothing = 10.0f }).IsOk());
    registry.SetResource( ActiveCamera{ entity.Value() } );

    for ( int i = 0; i < 300; ++i )
    {
        asge::game::systems::CameraSystem(registry, renderer, 1.0f / 60.0f);
    }

    EXPECT_NEAR(renderer.GetCamera().m_X, 100.0f, 0.01f); // 500 - 800/2
    EXPECT_NEAR(renderer.GetCamera().m_Y, 0.0f, 0.01f);   // 300 - 600/2
}

// ─── AnimatorSystem ──────────────────────────────────────────────────────────────

class AnimatorSystemTest : public ::testing::Test
{
protected:
    std::filesystem::path m_Dir;
    asge::filesystem::VirtualFileSystem m_Vfs;
    asge::game::asset::AssetManager m_Assets{ m_Vfs };
    FakeTexture m_Texture{ asge::math::Int2{ 32, 32 } };
    Registry m_Registry;

    static void WriteText(std::filesystem::path const& inPath, std::string const& inContent)
    {
        std::ofstream file(inPath, std::ios::trunc);
        file << inContent;
    }

    void SetUp() override
    {
        m_Dir = std::filesystem::temp_directory_path() / ("asge_animator_test_"
            + std::to_string(reinterpret_cast<std::uintptr_t>(this)));
        std::filesystem::create_directories(m_Dir);

        // a: 2 frames of 8x8 at x = 0, 8. b: 3 frames at x = 0, 8, 16.
        WriteText(m_Dir / "a.toml", "[FrameTable]\nx = 0.0\ny = 0.0\nw = 8.0\nh = 8.0\ncolumns = 2\ncount = 2\n");
        WriteText(m_Dir / "b.toml", "[FrameTable]\nx = 0.0\ny = 0.0\nw = 8.0\nh = 8.0\ncolumns = 3\ncount = 3\n");
        WriteText(m_Dir / "m.animsm",
            "<AnimStateMachine initial=\"idle\">\n"
            "<Flags>\n<Flag name=\"go\"/>\n</Flags>\n"
            "<Triggers>\n<Trigger name=\"hit\"/>\n</Triggers>\n"
            "<Clips>\n<Clip name=\"a\"/>\n<Clip name=\"b\"/>\n</Clips>\n"
            "<State name=\"idle\" clip=\"a\" end=\"loop\">\n"
            "<Transition to=\"act\" when=\"go\"/>\n"
            "<Transition to=\"act\" trigger=\"hit\"/>\n"
            "</State>\n"
            "<State name=\"act\" clip=\"b\" end=\"hold\"/>\n"
            "</AnimStateMachine>\n");
        WriteText(m_Dir / "set.xml",
            "<AnimClipSet machine=\"t/m.animsm\">\n"
            "<Clip name=\"a\" path=\"t/a.toml\" frameDuration=\"0.1\"/>\n"
            "<Clip name=\"b\" path=\"t/b.toml\" frameDuration=\"0.1\"/>\n"
            "</AnimClipSet>\n");
        ASSERT_TRUE(m_Vfs.Mount("t", m_Dir.string()).IsOk());
    }

    void TearDown() override
    {
        std::error_code ec;
        std::filesystem::remove_all(m_Dir, ec);
    }

    // Spawns a Sprite + Animator, with the clip set resolved unless told otherwise.
    Entity Spawn(Animator inAnimator = {}, bool inResolved = true)
    {
        auto entity = m_Registry.CreateEntity();
        EXPECT_TRUE(entity.IsOk());
        EXPECT_TRUE(m_Registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &m_Texture }).IsOk());
        if (inResolved)
        {
            auto set = m_Assets.GetClipSet("t/set.xml");
            EXPECT_TRUE(set.IsOk());
            EXPECT_TRUE(set.Value()->Get().IsResolved() || set.Value()->Get().ResolveAssets(m_Assets).IsOk());
            inAnimator.m_ClipSet = set.Value();
        }
        EXPECT_TRUE(m_Registry.AddComponent(entity.Value(), std::move(inAnimator)).IsOk());
        return entity.Value();
    }

    Animator& AnimatorOf(Entity inEntity)
    {
        return m_Registry.GetComponent<Animator>(inEntity).Value().get();
    }

    Sprite& SpriteOf(Entity inEntity)
    {
        return m_Registry.GetComponent<Sprite>(inEntity).Value().get();
    }

    std::uint16_t StateId(Entity inEntity, asge::str::StringView inName)
    {
        return AnimatorOf(inEntity).m_ClipSet->Get().Machine().FindState(inName).Value();
    }
};

TEST_F(AnimatorSystemTest, ReloadAssetOfAFrameTableDropsTheClipSetAnimatorsBindingIt)
{
    auto entity = Spawn();
    auto const stale = AnimatorOf(entity).m_ClipSet;
    ASSERT_NE(stale, nullptr);

    m_Assets.ReloadAsset("t/b.toml", m_Registry);

    EXPECT_EQ(AnimatorOf(entity).m_ClipSet, nullptr);
    auto fresh = m_Assets.GetClipSet("t/set.xml");
    ASSERT_TRUE(fresh.IsOk());
    EXPECT_NE(fresh.Value(), stale); // loaded again, not the cached clip set
}

TEST_F(AnimatorSystemTest, FirstUpdateEntersInitialStateAndAdvancesOnceFrameDurationElapses)
{
    Entity entity = Spawn();

    asge::game::systems::AnimatorSystem(m_Registry, 0.1f);

    EXPECT_TRUE(AnimatorOf(entity).m_Started);
    EXPECT_EQ(AnimatorOf(entity).m_State, StateId(entity, "idle"));
    EXPECT_EQ(AnimatorOf(entity).m_Frame, 1u);
    ASSERT_TRUE(SpriteOf(entity).m_SourceRect.has_value());
    EXPECT_FLOAT_EQ(SpriteOf(entity).m_SourceRect->m_X, 8.0f);
}

TEST_F(AnimatorSystemTest, LoopingStateWrapsToFrameZeroPastTheLastFrame)
{
    Entity entity = Spawn();

    asge::game::systems::AnimatorSystem(m_Registry, 0.2f);

    EXPECT_EQ(AnimatorOf(entity).m_Frame, 0u);
    EXPECT_NE(AnimatorOf(entity).m_Status, AnimStatus::Finished);
}

TEST_F(AnimatorSystemTest, PlaybackSpeedScalesAdvancement)
{
    Entity entity = Spawn(Animator{ .m_PlaybackSpeed = 2.0f });

    asge::game::systems::AnimatorSystem(m_Registry, 0.05f);

    EXPECT_EQ(AnimatorOf(entity).m_Frame, 1u);
}

TEST_F(AnimatorSystemTest, NonPositivePlaybackSpeedDoesNotAdvance)
{
    Entity entity = Spawn(Animator{ .m_PlaybackSpeed = 0.0f });

    asge::game::systems::AnimatorSystem(m_Registry, 1.0f);

    EXPECT_EQ(AnimatorOf(entity).m_Frame, 0u);
}

TEST_F(AnimatorSystemTest, SettingAFlagTransitionsToTheNextState)
{
    Entity entity = Spawn();
    asge::game::systems::AnimatorSystem(m_Registry, 0.0f);
    ASSERT_TRUE(asge::game::components::SetFlag(AnimatorOf(entity), "go", true));

    asge::game::systems::AnimatorSystem(m_Registry, 0.0f);

    EXPECT_EQ(AnimatorOf(entity).m_State, StateId(entity, "act"));
    EXPECT_EQ(AnimatorOf(entity).m_Frame, 0u);
}

TEST_F(AnimatorSystemTest, FiredTriggerTransitionsAndIsConsumed)
{
    Entity entity = Spawn();
    asge::game::systems::AnimatorSystem(m_Registry, 0.0f);
    ASSERT_TRUE(asge::game::components::Fire(AnimatorOf(entity), "hit"));

    asge::game::systems::AnimatorSystem(m_Registry, 0.0f);

    EXPECT_EQ(AnimatorOf(entity).m_State, StateId(entity, "act"));
    EXPECT_EQ(AnimatorOf(entity).m_Triggers, 0u);
}

TEST_F(AnimatorSystemTest, HoldStateClampsOnLastFrameAndFinishesOnce)
{
    Entity entity = Spawn();
    asge::game::systems::AnimatorSystem(m_Registry, 0.0f);
    ASSERT_TRUE(asge::game::components::SetFlag(AnimatorOf(entity), "go", true));
    asge::game::systems::AnimatorSystem(m_Registry, 0.0f); // enters "act"

    int finished = 0;
    Entity finishedEntity = Entity::Null();
    auto conn = asge::game::signals::OnAnimationFinished().Connect(
        [&](Entity inEntity) { ++finished; finishedEntity = inEntity; });

    asge::game::systems::AnimatorSystem(m_Registry, 1.0f); // well past the end
    asge::game::systems::AnimatorSystem(m_Registry, 1.0f); // already finished: must not re-emit

    EXPECT_EQ(AnimatorOf(entity).m_Status, AnimStatus::Finished);
    EXPECT_TRUE(asge::game::components::IsFinished(AnimatorOf(entity)));
    EXPECT_EQ(AnimatorOf(entity).m_Frame, 2u);
    EXPECT_EQ(finished, 1);
    EXPECT_EQ(finishedEntity, entity);
    EXPECT_FLOAT_EQ(SpriteOf(entity).m_SourceRect->m_X, 16.0f);
}

TEST_F(AnimatorSystemTest, LoopingStateNeverEmitsFinished)
{
    Spawn();
    int finished = 0;
    auto conn = asge::game::signals::OnAnimationFinished().Connect([&](Entity) { ++finished; });

    asge::game::systems::AnimatorSystem(m_Registry, 1.0f);

    EXPECT_EQ(finished, 0);
}

TEST_F(AnimatorSystemTest, StartPlayingFalseLeavesTheSpriteCropUntouched)
{
    Entity entity = Spawn(Animator{ .m_StartPlaying = false });

    asge::game::systems::AnimatorSystem(m_Registry, 1.0f);

    EXPECT_EQ(AnimatorOf(entity).m_Status, AnimStatus::Stopped);
    EXPECT_EQ(AnimatorOf(entity).m_Frame, 0u);
    EXPECT_FALSE(SpriteOf(entity).m_SourceRect.has_value());
}

TEST_F(AnimatorSystemTest, StoppingRestoresTheSpritesOwnSourceRectAndResumeContinues)
{
    Entity entity = Spawn();
    SpriteOf(entity).m_SourceRect = asge::math::Rect{ 1.0f, 2.0f, 3.0f, 4.0f };
    asge::game::systems::AnimatorSystem(m_Registry, 0.1f);
    ASSERT_FLOAT_EQ(SpriteOf(entity).m_SourceRect->m_X, 8.0f);

    asge::game::components::Stop(AnimatorOf(entity));
    asge::game::systems::AnimatorSystem(m_Registry, 0.1f);

    EXPECT_FLOAT_EQ(SpriteOf(entity).m_SourceRect->m_X, 1.0f);
    EXPECT_FLOAT_EQ(SpriteOf(entity).m_SourceRect->m_Width, 3.0f);

    asge::game::components::Resume(AnimatorOf(entity));
    asge::game::systems::AnimatorSystem(m_Registry, 0.1f);

    EXPECT_EQ(AnimatorOf(entity).m_Status, AnimStatus::Playing);
    EXPECT_FLOAT_EQ(SpriteOf(entity).m_SourceRect->m_Width, 8.0f);
}

TEST_F(AnimatorSystemTest, UnresolvedClipSetIsSkippedRatherThanCrashing)
{
    Entity entity = Spawn(Animator{}, false);

    asge::game::systems::AnimatorSystem(m_Registry, 1.0f);

    EXPECT_FALSE(AnimatorOf(entity).m_Started);
    EXPECT_FALSE(SpriteOf(entity).m_SourceRect.has_value());
}

TEST_F(AnimatorSystemTest, NullTextureIsSkipped)
{
    Entity entity = Spawn();
    SpriteOf(entity).m_Texture = nullptr;

    asge::game::systems::AnimatorSystem(m_Registry, 1.0f);

    EXPECT_EQ(AnimatorOf(entity).m_Frame, 0u);
    EXPECT_FALSE(SpriteOf(entity).m_SourceRect.has_value());
}

// ─── RenderPipeline ──────────────────────────────────────────────────────────────

TEST_F(AnimatorSystemTest, RenderPipelineAdvancesTheAnimatorThenDrawsTheUpdatedFrame)
{
    RecordingRenderer renderer;
    Entity entity = Spawn();
    ASSERT_TRUE(m_Registry.AddComponent(entity, Transform{}).IsOk());

    asge::game::systems::RenderPipeline(m_Registry, renderer, 0.1f);

    ASSERT_EQ(renderer.m_Calls.size(), 1u);
    EXPECT_TRUE(renderer.m_Calls[0].m_HadSourceRect);
    EXPECT_EQ(AnimatorOf(entity).m_Frame, 1u);
}


// ─── Directional variants ─────────────────────────────────────────────────────

// Writes a clip set whose clip "a" has inVariants frame tables (variant i starts at x = i * 100) and "b" the usual table.
std::string WriteDirectionalSet(std::filesystem::path const& inDir, int inVariants)
{
    std::string clip = "<Clip name=\"a\" frameDuration=\"0.1\">\n";
    for (int i = 0; i < inVariants; ++i)
    {
        std::ofstream(inDir / ("v" + std::to_string(i) + ".toml"), std::ios::trunc)
            << "[FrameTable]\nx = " << i * 100 << ".0\ny = 0.0\nw = 8.0\nh = 8.0\ncolumns = 2\ncount = 2\n";
        clip += "<Variant path=\"t/v" + std::to_string(i) + ".toml\"/>\n";
    }
    clip += "</Clip>\n";

    std::string const name = "dir" + std::to_string(inVariants) + ".xml";
    std::ofstream(inDir / name, std::ios::trunc)
        << "<AnimClipSet machine=\"t/m.animsm\">\n" << clip
        << "<Clip name=\"b\" path=\"t/b.toml\" frameDuration=\"0.1\"/>\n</AnimClipSet>\n";
    return "t/" + name;
}

// Screen-space direction of a bearing in degrees clockwise from north.
asge::math::Float2 Bearing(float inDegrees)
{
    float const rad = inDegrees * asge::math::kPi / 180.0f;
    return { std::sin(rad), -std::cos(rad) };
}

class DirectionalAnimatorTest : public AnimatorSystemTest
{
protected:
    Entity SpawnFacing(int inVariants, asge::math::Float2 inHeading)
    {
        auto set = m_Assets.GetClipSet(WriteDirectionalSet(m_Dir, inVariants));
        EXPECT_TRUE(set.IsOk());
        EXPECT_TRUE(set.Value()->Get().ResolveAssets(m_Assets).IsOk());

        Animator animator;
        animator.m_ClipSet = set.Value();
        animator.m_Heading = inHeading;
        auto entity = m_Registry.CreateEntity();
        EXPECT_TRUE(m_Registry.AddComponent(entity.Value(), Sprite{ .m_Texture = &m_Texture }).IsOk());
        EXPECT_TRUE(m_Registry.AddComponent(entity.Value(), std::move(animator)).IsOk());
        return entity.Value();
    }

    float RectX(Entity inEntity)
    {
        return SpriteOf(inEntity).m_SourceRect.value().m_X;
    }
};

TEST_F(DirectionalAnimatorTest, FourVariantsFaceNorthEastSouthWest)
{
    float const expected[] = { 0.0f, 100.0f, 200.0f, 300.0f };
    float const bearings[] = { 0.0f, 90.0f, 180.0f, 270.0f };
    for (int i = 0; i < 4; ++i)
    {
        Entity entity = SpawnFacing(4, Bearing(bearings[i]));
        asge::game::systems::AnimatorSystem(m_Registry, 0.01f);
        EXPECT_FLOAT_EQ(RectX(entity), expected[i]) << "bearing " << bearings[i];
    }
}

TEST_F(DirectionalAnimatorTest, EightVariantsIncludeTheDiagonals)
{
    Entity northEast = SpawnFacing(8, Bearing(45.0f));
    Entity southWest = SpawnFacing(8, Bearing(225.0f));
    asge::game::systems::AnimatorSystem(m_Registry, 0.01f);
    EXPECT_FLOAT_EQ(RectX(northEast), 100.0f);
    EXPECT_FLOAT_EQ(RectX(southWest), 500.0f);
}

TEST_F(DirectionalAnimatorTest, ThreeVariantsSplitTheCircleIntoThirds)
{
    Entity entity = SpawnFacing(3, Bearing(130.0f));
    asge::game::systems::AnimatorSystem(m_Registry, 0.01f);
    EXPECT_FLOAT_EQ(RectX(entity), 100.0f); // variant 1 is centred on 120 degrees
}

TEST_F(DirectionalAnimatorTest, ChangingTheHeadingSwitchesVariantAndKeepsTheFrame)
{
    Entity entity = SpawnFacing(4, Bearing(180.0f));
    asge::game::systems::AnimatorSystem(m_Registry, 0.1f);
    ASSERT_EQ(AnimatorOf(entity).m_Frame, 1u);
    EXPECT_FLOAT_EQ(RectX(entity), 208.0f);

    asge::game::components::SetHeading(AnimatorOf(entity), Bearing(270.0f));
    asge::game::systems::AnimatorSystem(m_Registry, 0.01f);

    EXPECT_EQ(AnimatorOf(entity).m_Frame, 1u);
    EXPECT_FLOAT_EQ(RectX(entity), 308.0f);
}

TEST_F(DirectionalAnimatorTest, AHeadingJustPastABoundaryDoesNotFlipTheVariant)
{
    Entity entity = SpawnFacing(4, Bearing(90.0f));
    asge::game::systems::AnimatorSystem(m_Registry, 0.01f);
    ASSERT_FLOAT_EQ(RectX(entity), 100.0f);

    asge::game::components::SetHeading(AnimatorOf(entity), Bearing(137.0f)); // slightly nearer south
    asge::game::systems::AnimatorSystem(m_Registry, 0.01f);
    EXPECT_FLOAT_EQ(RectX(entity), 100.0f);

    asge::game::components::SetHeading(AnimatorOf(entity), Bearing(160.0f));
    asge::game::systems::AnimatorSystem(m_Registry, 0.01f);
    EXPECT_FLOAT_EQ(RectX(entity), 200.0f);
}

TEST_F(DirectionalAnimatorTest, ASingleVariantClipIgnoresTheHeading)
{
    Entity entity = Spawn();
    asge::game::components::SetHeading(AnimatorOf(entity), Bearing(270.0f));
    asge::game::systems::AnimatorSystem(m_Registry, 0.01f);
    EXPECT_FLOAT_EQ(RectX(entity), 0.0f);
}

TEST_F(DirectionalAnimatorTest, SetHeadingIgnoresAZeroOrNonFiniteVector)
{
    Animator animator;
    asge::game::components::SetHeading(animator, { 0.0f, 0.0f });
    asge::game::components::SetHeading(animator, { std::nanf(""), 1.0f });
    EXPECT_FLOAT_EQ(animator.m_Heading.x(), 0.0f);
    EXPECT_FLOAT_EQ(animator.m_Heading.y(), 1.0f);

    asge::game::components::SetHeading(animator, { -3.0f, 0.0f });
    EXPECT_FLOAT_EQ(animator.m_Heading.x(), -3.0f);
}

// ─── Heading sources ──────────────────────────────────────────────────────────

TEST_F(DirectionalAnimatorTest, AMovingPathFollowerFacesItsPathHeading)
{
    Entity entity = SpawnFacing(4, Bearing(180.0f));
    ASSERT_TRUE(m_Registry.AddComponent(entity, asge::game::components::PathFollow{
        .m_Traveled = 5.0f, .m_Heading = { -1.0f, 0.0f } }).IsOk());

    asge::game::systems::AnimatorSystem(m_Registry, 0.01f);

    EXPECT_FLOAT_EQ(RectX(entity), 300.0f); // west
}

TEST_F(DirectionalAnimatorTest, APathFollowerThatHasNotMovedYetDoesNotOverrideTheHeading)
{
    Entity entity = SpawnFacing(4, Bearing(180.0f));
    ASSERT_TRUE(m_Registry.AddComponent(entity, asge::game::components::PathFollow{}).IsOk());

    asge::game::systems::AnimatorSystem(m_Registry, 0.01f);

    EXPECT_FLOAT_EQ(RectX(entity), 200.0f); // still south, not the default +X
}

TEST_F(DirectionalAnimatorTest, APausedOrFinishedPathFollowerLeavesTheHeadingToTheGame)
{
    Entity paused = SpawnFacing(4, Bearing(180.0f));
    Entity finished = SpawnFacing(4, Bearing(180.0f));
    ASSERT_TRUE(m_Registry.AddComponent(paused, asge::game::components::PathFollow{
        .m_Traveled = 5.0f, .m_Paused = true, .m_Heading = { -1.0f, 0.0f } }).IsOk());
    ASSERT_TRUE(m_Registry.AddComponent(finished, asge::game::components::PathFollow{
        .m_Traveled = 5.0f, .m_Finished = true, .m_Heading = { -1.0f, 0.0f } }).IsOk());

    asge::game::systems::AnimatorSystem(m_Registry, 0.01f);

    EXPECT_FLOAT_EQ(RectX(paused), 200.0f);
    EXPECT_FLOAT_EQ(RectX(finished), 200.0f);
}

TEST_F(DirectionalAnimatorTest, AMovingVelocityGivesTheHeading)
{
    Entity entity = SpawnFacing(4, Bearing(180.0f));
    ASSERT_TRUE(m_Registry.AddComponent(entity, asge::game::components::Velocity{ .m_DX = 40.0f, .m_DY = 0.0f }).IsOk());

    asge::game::systems::AnimatorSystem(m_Registry, 0.01f);

    EXPECT_FLOAT_EQ(RectX(entity), 100.0f); // east
}

TEST_F(DirectionalAnimatorTest, AStoppedEntityKeepsTheDirectionItLastMoved)
{
    Entity entity = SpawnFacing(4, Bearing(180.0f));
    ASSERT_TRUE(m_Registry.AddComponent(entity, asge::game::components::Velocity{ .m_DX = 0.0f, .m_DY = -40.0f }).IsOk());
    asge::game::systems::AnimatorSystem(m_Registry, 0.01f);
    ASSERT_FLOAT_EQ(RectX(entity), 0.0f); // north

    m_Registry.GetComponent<asge::game::components::Velocity>(entity).Value().get() = {};
    asge::game::systems::AnimatorSystem(m_Registry, 0.01f);

    EXPECT_FLOAT_EQ(RectX(entity), 0.0f);
}

TEST_F(DirectionalAnimatorTest, APathFollowerWinsOverItsVelocity)
{
    Entity entity = SpawnFacing(4, Bearing(180.0f));
    ASSERT_TRUE(m_Registry.AddComponent(entity, asge::game::components::PathFollow{
        .m_Traveled = 5.0f, .m_Heading = { 0.0f, -1.0f } }).IsOk());
    ASSERT_TRUE(m_Registry.AddComponent(entity, asge::game::components::Velocity{ .m_DX = 40.0f, .m_DY = 0.0f }).IsOk());

    asge::game::systems::AnimatorSystem(m_Registry, 0.01f);

    EXPECT_FLOAT_EQ(RectX(entity), 0.0f); // north from the path, not east from the velocity
}

// ─── ScreenFadeSystem ────────────────────────────────────────────────────────────

TEST(ScreenFadeSystemTest, NoResourceSet_DrawsNothing)
{
    Registry registry;
    RecordingRenderer renderer;

    asge::game::systems::ScreenFadeSystem(registry, renderer, 0.1f);

    EXPECT_TRUE(renderer.m_RectCalls.empty());
}

TEST(ScreenFadeSystemTest, ZeroAmount_DrawsNothing)
{
    Registry registry;
    RecordingRenderer renderer;
    registry.SetResource(ScreenFade{});

    asge::game::systems::ScreenFadeSystem(registry, renderer, 0.1f);

    EXPECT_TRUE(renderer.m_RectCalls.empty());
}

TEST(ScreenFadeSystemTest, Amount_DrawsAFullViewportOverlayWithThatOpacity)
{
    Registry registry;
    RecordingRenderer renderer;
    ScreenFade fade;
    fade.Set(0.5f);
    registry.SetResource(fade);

    asge::game::systems::ScreenFadeSystem(registry, renderer, 0.1f);

    ASSERT_EQ(renderer.m_RectCalls.size(), 1u);
    auto const& call = renderer.m_RectCalls[0];
    EXPECT_TRUE(call.m_Fill);
    EXPECT_FLOAT_EQ(call.m_Rect.m_Width, 800.0f);
    EXPECT_FLOAT_EQ(call.m_Rect.m_Height, 600.0f);
    EXPECT_EQ(call.m_Color.a, 128);
}

TEST(ScreenFadeSystemTest, FadeTo_EasesTheAmountOverTheDuration)
{
    Registry registry;
    RecordingRenderer renderer;
    ScreenFade fade;
    fade.FadeTo(1.0f, 1.0f);
    registry.SetResource(fade);

    asge::game::systems::ScreenFadeSystem(registry, renderer, 0.5f);
    EXPECT_FLOAT_EQ(registry.GetResource<ScreenFade>().Value().get().m_Amount, 0.5f);
    EXPECT_TRUE(registry.GetResource<ScreenFade>().Value().get().IsFading());

    asge::game::systems::ScreenFadeSystem(registry, renderer, 0.5f);
    EXPECT_FLOAT_EQ(registry.GetResource<ScreenFade>().Value().get().m_Amount, 1.0f);
    EXPECT_FALSE(registry.GetResource<ScreenFade>().Value().get().IsFading());
}

TEST(ScreenFadeSystemTest, FadeTo_StartsFromTheCurrentAmountAndHonoursTheEasing)
{
    Registry registry;
    RecordingRenderer renderer;
    ScreenFade fade;
    fade.Set(1.0f);
    fade.FadeTo(0.0f, 1.0f, asge::math::Easing::InQuad);
    registry.SetResource(fade);

    asge::game::systems::ScreenFadeSystem(registry, renderer, 0.5f);

    // InQuad at t = 0.5 is 0.25, so 1 -> 0 has only dropped to 0.75
    EXPECT_FLOAT_EQ(registry.GetResource<ScreenFade>().Value().get().m_Amount, 0.75f);
}

TEST(ScreenFadeSystemTest, ZeroDuration_SnapsToTheTargetOnTheNextUpdate)
{
    Registry registry;
    RecordingRenderer renderer;
    ScreenFade fade;
    fade.FadeTo(1.0f, 0.0f);
    registry.SetResource(fade);

    asge::game::systems::ScreenFadeSystem(registry, renderer, 0.016f);

    EXPECT_FLOAT_EQ(registry.GetResource<ScreenFade>().Value().get().m_Amount, 1.0f);
}

TEST(ScreenFadeTest, Set_CancelsARunningFadeAndClamps)
{
    ScreenFade fade;
    fade.FadeTo(1.0f, 1.0f);

    fade.Set(5.0f);

    EXPECT_FLOAT_EQ(fade.m_Amount, 1.0f);
    EXPECT_FALSE(fade.IsFading());
}

TEST(ScreenFadeSystemTest, RenderPipeline_DrawsTheFadeOverTheFrame)
{
    Registry registry;
    RecordingRenderer renderer;
    ScreenFade fade;
    fade.Set(1.0f);
    registry.SetResource(fade);

    asge::game::systems::RenderPipeline(registry, renderer, 0.016f);

    ASSERT_EQ(renderer.m_RectCalls.size(), 1u);
    EXPECT_EQ(renderer.m_RectCalls[0].m_Color.a, 255);
}
}

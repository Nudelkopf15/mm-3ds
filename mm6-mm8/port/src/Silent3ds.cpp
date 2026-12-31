// Silent stand-ins for video, debug overlays and the renderer choice. They let the game logic run on its own.
#include <map>
#include <memory>
#include <string>
#include <utility>
#include "Engine/EngineIocContainer.h"
#include "CtrRenderer.h"
#include "Engine/Graphics/Renderer/RendererFactory.h"
#include "GUI/Overlay/Overlay.h"
#include "GUI/Overlay/OverlaySystem.h"
#include "Media/Audio/AudioPlayer.h"
#include "Media/MediaPlayer.h"
LogCategory OverlaySystem::OverlayLogCategory("Overlay");
OverlaySystem::OverlaySystem(Renderer &r, PlatformApplication &a) : _renderer(r), _application(a) {}
OverlaySystem::~OverlaySystem() = default;
void OverlaySystem::addOverlay(std::string_view, std::unique_ptr<Overlay>) {}
void OverlaySystem::removeOverlay(std::string_view) {}
bool OverlaySystem::isEnabled() const { return false; }
void OverlaySystem::setEnabled(bool) {}
void OverlaySystem::drawOverlays() {}
std::unique_ptr<Renderer> RendererFactory::createRenderer(RendererType type, std::shared_ptr<GameConfig> config) {
    if (type != RENDERER_NULL)
        return std::make_unique<CtrRenderer>(config, EngineIocContainer::ResolveDecalBuilder(), EngineIocContainer::ResolveSpellFxRenderer(), EngineIocContainer::ResolveParticleEngine(), EngineIocContainer::ResolveVis());
    return std::make_unique<NullRenderer>(config, EngineIocContainer::ResolveDecalBuilder(), EngineIocContainer::ResolveSpellFxRenderer(), EngineIocContainer::ResolveParticleEngine(), EngineIocContainer::ResolveVis());
}

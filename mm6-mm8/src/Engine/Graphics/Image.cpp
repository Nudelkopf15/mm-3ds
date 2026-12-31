#include "CtrDisk.h"
#include "Engine/Graphics/Image.h"

#include "Library/Logger/Logger.h"

#include <cassert>
#include <utility>
#include <memory>
#include <string>
#include <unordered_set>

#include "Engine/Graphics/ImageLoader.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/AssetsManager.h"

TextureRenderId ctrCreateInParts(ImageLoader &loader); // In CtrRenderer.cpp.

void ctrForgetImage(GraphicsImage *image);

// All images there are. Some windows release a picture that another one has already released.
static std::unordered_set<const GraphicsImage *> &alive() { static std::unordered_set<const GraphicsImage *> result; return result; }

#ifdef _GLIBCXX_ASSERTIONS
#define CHECK_ALIVE(image) do { if (!alive().contains(image)) { printf("BILD WEG %p\n", (const void *)(image)); fflush(stdout); abort(); } } while (0)
#else
#define CHECK_ALIVE(image) do {} while (0)
#endif

GraphicsImage::GraphicsImage() { alive().insert(this); }
GraphicsImage::~GraphicsImage() = default;

GraphicsImage *GraphicsImage::Create(RgbaImage image) {
    GraphicsImage *result = new GraphicsImage();
    result->_size = image.size();
    result->_rgba = std::move(image);
    result->_renderId = render->CreateTexture(*result->_rgba);
    if (result->_renderId.value() == 0)
        result->_renderId = TextureRenderId(); // No memory right now, `renderId` tries again.
    return result;
}

GraphicsImage *GraphicsImage::Create(RgbaImage image, int scale) {
    GraphicsImage *result = Create(std::move(image));
    result->_scale = scale;
    return result;
}

GraphicsImage *GraphicsImage::Create(int width, int height) {
    assert(width > 0 && height > 0);
    return Create(RgbaImage::solid(Color(), width, height));
}

GraphicsImage *GraphicsImage::Create(Sizei size) {
    return Create(size.w, size.h);
}

GraphicsImage *GraphicsImage::Create(std::unique_ptr<ImageLoader> loader) {
    GraphicsImage *result = new GraphicsImage();
    result->_name = loader->GetResourceName();
    result->_loader = std::move(loader);
    return result;
}

int GraphicsImage::width() { return size().w; }
int GraphicsImage::height() { return size().h; }

Sizei GraphicsImage::size() {
    CHECK_ALIVE(this);
    if (!_size) {
        CtrTimed timed("Groesse", _name);
        _size = ctrIsPainting(_name) ? ctrKeptSize(_name) : Sizei();
        if (_size->w <= 0)
            _size = _loader->loadSize();
    }
    return {_size->w / _scale, _size->h / _scale};
}

RgbaImage &GraphicsImage::rgba() {
    CHECK_ALIVE(this);
    if (!_rgba) {
        CtrTimed timed("Bild", _name);
        _rgba.emplace();
        if (_loader)
            _loader->Load(&*_rgba);
        _size = _rgba->size();
    }
    return *_rgba;
}

const std::string &GraphicsImage::name() {
    return _name;
}

void GraphicsImage::release() {
    if (!alive().erase(this)) // E.g. two people with the same portrait in a house.
        return;
    ctrForgetImage(this);
    if (_loader) {
        // Everything else might already have a new image of the same name.
        if (!assets->releaseSprite(this) && !assets->releaseImage(this))
            assets->releaseBitmap(this);
    }

    releaseRenderId();

    delete this;
}

[[nodiscard]] TextureRenderId GraphicsImage::renderId() {
    CHECK_ALIVE(this);
    if (!_renderId) {
        if (_retryIn > 0) { _retryIn--; return TextureRenderId(); }
        try {
            if (_loader && !_rgba && ctrIsPainting(_name)) { // Large paintings are unpacked once and then kept on the card.
                _renderId = TextureRenderId(reinterpret_cast<intptr_t>(ctrKeptPainting(_name, [&] { return reinterpret_cast<CtrTexture *>(render->CreateTexture(rgba()).value()); })));
            }
            if (!_renderId && _loader && !_rgba)
                _renderId = ctrCreateInParts(*_loader);
            if (!_renderId)
                _renderId = render->CreateTexture(rgba());
        } catch (const std::exception &e) { // Not even enough memory to unpack it. Better a missing picture than the end of the game.
            MM_ERROR("Can't load '{}': {}", _name, e.what());
            _renderId = TextureRenderId(0);
        }
        if (_renderId.value() == 0) { // No memory right now, but there might be some later.
            _renderId = TextureRenderId();
            dropPixels(); // Would only take away more of it.
            _retryIn = 10;
            return TextureRenderId();
        }
        if (_textureOnly) _rgba.reset();
        dropPixels(); // Too little memory to keep a second copy around, `rgba` loads it again if needed.
    }

    return _renderId;
}

void GraphicsImage::releaseRenderId() {
    if (!_renderId)
        return;

    render->DeleteTexture(_renderId);
    _renderId = TextureRenderId();
}

lod::LodLevels GraphicsImage::loadLevels() {
    lod::LodLevels result = _loader && !_rgba ? _loader->loadLevels() : lod::LodLevels();
    if (!_size && result.count) _size = result.size; // Saves looking for it in the archive.
    return result;
}

const LodReader::LodRegion *GraphicsImage::levelsRegion() const { return _loader && !_rgba ? _loader->levelsRegion() : nullptr; }
void GraphicsImage::finishLevels(lod::LodLevels *levels) {
    if (!_size && levels->count) _size = levels->size;
    _loader->finishLevels(levels);
}

GrayscaleImage GraphicsImage::loadIndices() const {
    return _loader ? _loader->loadIndices() : GrayscaleImage();
}

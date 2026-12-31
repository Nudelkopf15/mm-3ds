#include "CtrDisk.h"
#include "Engine/Graphics/Image.h"

#include "Library/Logger/Logger.h"

#include <cassert>
#include <utility>
#include <memory>
#include <string>

#include "Engine/Graphics/ImageLoader.h"
#include "Engine/Graphics/Renderer/Renderer.h"

GraphicsImage::GraphicsImage() = default;

#ifdef __3DS__
void ctrForgetImage(GraphicsImage *image);
#endif

GraphicsImage::~GraphicsImage() {
#ifdef __3DS__
    ctrForgetImage(this);
#endif
    if (render) // GPU textures go away with the GL context once the renderer is shut down.
        releaseRenderId();
}

std::unique_ptr<GraphicsImage> GraphicsImage::Create(RgbaImage image) {
    std::unique_ptr<GraphicsImage> result(new GraphicsImage());
    result->_size = image.size();
    result->_rgba = std::move(image);
    result->_renderId = render->CreateTexture(*result->_rgba);
#ifdef __3DS__
    if (result->_renderId.value() == 0)
        result->_renderId = TextureRenderId(); // No memory right now, `renderId` tries again.
#endif
    return result;
}

std::unique_ptr<GraphicsImage> GraphicsImage::Create(int width, int height) {
    assert(width > 0 && height > 0);
    return Create(RgbaImage::solid(Color(), width, height));
}

std::unique_ptr<GraphicsImage> GraphicsImage::Create(Sizei size) {
    return Create(size.w, size.h);
}

std::unique_ptr<GraphicsImage> GraphicsImage::Create(std::unique_ptr<ImageLoader> loader) {
    std::unique_ptr<GraphicsImage> result(new GraphicsImage());
    result->_name = loader->name();
    result->_loader = std::move(loader);
    return result;
}

int GraphicsImage::width() {
    return size().w;
}

int GraphicsImage::height() {
    return size().h;
}

Sizei GraphicsImage::size() {
    if (!_size) {
        CtrTimed timed("Groesse", _name);
        _size = ctrIsPainting(_name) ? ctrKeptSize(_name) : Sizei();
        if (!*_size)
            _size = _loader->loadSize();
    }
    return *_size;
}

RgbaImage &GraphicsImage::rgba() {
    if (!_rgba) {
        CtrTimed timed("Bild", _name);
        _rgba = _loader->loadRgba();
        assert(!_size || _rgba->size() == *_size);
        _size = _rgba->size();
    }
    return *_rgba;
}

const std::string &GraphicsImage::name() {
    return _name;
}

[[nodiscard]] TextureRenderId GraphicsImage::renderId() {
    if (!_renderId) {
#ifdef __3DS__
        if (_retryIn > 0) { _retryIn--; return TextureRenderId(); }
#endif
#ifdef __3DS__
        try {
            if (_loader && !_rgba && ctrIsPainting(_name)) // Large paintings are unpacked once and then kept on the card.
                _renderId = TextureRenderId(reinterpret_cast<intptr_t>(ctrKeptPainting(_name, [&] { return reinterpret_cast<CtrTexture *>(render->CreateTexture(rgba()).value()); })));
            else
                _renderId = render->CreateTexture(rgba());
        } catch (const std::exception &e) { // Not even enough memory to unpack it. Better a missing picture than the end of the game.
            MM_ERROR("Can't load '{}': {}", _name, e.what());
            _renderId = TextureRenderId(0);
        }
#else
        _renderId = render->CreateTexture(rgba());
#endif
#ifdef __3DS__
        if (_renderId.value() == 0) { // No memory right now, but there might be some on the next frame.
            _renderId = TextureRenderId();
            dropPixels(); // Would only take away more of it.
            _retryIn = 10;
            return TextureRenderId();
        }
        if (_textureOnly) _rgba.reset();
        dropPixels(); // Too little memory to keep a second copy around, `rgba` loads it again if needed.
#endif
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

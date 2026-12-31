#pragma once
#include "Library/LodFormats/LodFormats.h"
#include <3ds.h>
#include <citro3d.h>
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <vector>
#include <glm/glm.hpp>
#include "CtrTexture.h"
#include "Engine/Graphics/Image.h"
#include "Library/Geometry/Rect.h"
#include "Library/Color/Color.h"
#include "Library/Geometry/Rect.h"
#include "Library/Geometry/Vec.h"

struct CtrCamera {
    Vec3f pos;
    float yaw = 0, pitch = 0; // In game units, 2048 to a circle.
    float fovY = 60; // Degrees.
    float nearClip = 4, farClip = 16192;
    Recti viewport; // On the canvas.
};
struct CtrLight { Vec3f pos; float radius = 0; Colorf color; };
struct CtrLighting { Vec3f sun; Colorf ambient, diffuse; std::vector<CtrLight> lights; };
struct CtrFog { Colorf color; float weakDensity = 0, strongDensity = 0, weak = 0, strong = 0, clip = 0; };

/** One flat polygon of a building, in a form that doesn't depend on engine structures. */
struct CtrFace {
    std::shared_ptr<GraphicsImage> texture;
    int animation = 0; // Faces with the same non-zero animation share their current texture.
    bool water = false; // Uses the animated water texture.
    int flowU = 0, flowV = 0; // Texture scrolling directions.
    bool lava = false;
    Vec3f normal;
    int first = 0, count = 0; // Its corners in the lists below.
};

struct CtrFaces {
    std::vector<CtrFace> faces;
    std::vector<Vec3f> vertices;
    std::vector<Vec2f> texels; // Texture coordinates in pixels.
};

/**
 * Draws terrain and buildings. All geometry is prepared once per map and stays in memory; drawing just picks visible
 * blocks. `begin` has to be called on every frame before anything else, with the canvas already bound.
 */
class CtrWorld {
 public:
    struct Terrain {
        std::function<Vec3f(int x, int y)> vertex; // 128 x 128.
        std::function<std::array<Vec3f, 2>(int x, int y)> normals; // 127 x 127, for the top right and the bottom left half.
        std::function<std::shared_ptr<GraphicsImage>(int x, int y)> texture; // 127 x 127, null for water.
    };
    static constexpr int TILES = 127, BLOCK = 16, BLOCKS = 8;

    void init();
    void destroy();

    void begin(const CtrCamera &camera, const CtrLighting &lighting, const CtrFog &fog, int canvasHeight, Recti target);
    void end();

    bool hasTerrain() const { return _terrainVertices != nullptr; }
    void buildTerrain(const Terrain &terrain);
    void drawTerrain(CtrTexture *water);

    /** @param signature                Has to change whenever the result of `faces` does. */
    /** @param maxEdge                  Splits triangles with longer edges, as light is only calculated at their corners. 0 to disable. */
    void drawModel(int id, Vec3f center, float radius, uint32_t signature, const std::function<const CtrFaces &()> &source,
                   const std::function<std::shared_ptr<GraphicsImage>(int animation)> &animationFrame, CtrTexture *water, float seconds, float maxEdge = 0);

    /** Checking for changes takes time, so it's only done every eighth frame. @return Whether to pass 0 as signature to `drawModel`. */
    bool keepsSignature(int id, int frame) const { auto pos = _models.find(id); return pos != _models.end() && pos->second.vertices && (id + frame) % 8; }

    CtrTexture *texture(const std::shared_ptr<GraphicsImage> &image, bool repeat);
    /** With a picture that has been unpacked by the other core. */
    void addTexture(const std::shared_ptr<GraphicsImage> &image, bool repeat, const lod::LodLevels &levels);
    void releaseTerrain();
    void releaseModels();
    void collectGarbage(); // Call right after a new frame has been started.

    /** Same state as the last draw call, except for the texture. */
    void drawNext(CtrTexture *texture, int first, int count);
    uint64_t _begun = 0;

    /** @return                         Whether a sphere touches the visible part of the world. */
    bool isVisible(Vec3f center, float radius) const;
    /** With the first picture of a map everything is prepared, also what is not in view yet. Otherwise the game would stutter with every new room. Not for too long though. */
    bool buildsAhead() const { return _firstPicture && svcGetSystemTick() - _begun < 1200 * CPU_TICKS_PER_MSEC; }

    bool isFirstPicture() const { return _firstPicture; }
    bool isBuilt(int id) const { auto pos = _models.find(id); return pos != _models.end() && pos->second.signature; }
    bool hasTexture(GraphicsImage *image) const { return _textures.contains({image, true}); }
    bool alsoHidden = false; // Build the next model even if it's not in view.

    static bool draft; // For tests in an emulator: goes through all the motions, but doesn't have the GPU draw anything.
    int triangles = 0, batches = 0; // Since `begin`.
    size_t geometryBytes = 0;

 private:
    struct Vertex { s16 x, y, z, pad; s16 u, v; s8 nx, ny, nz, nw; };
    struct Batch { CtrTexture *texture; std::shared_ptr<GraphicsImage> image; int animation; bool water, lava; int flowU, flowV; float width, height; int first, count; };
    struct Block { Vec3f center; float radius = 0; std::vector<Batch> batches; };
    struct Model { Vertex *vertices = nullptr; int count = 0; uint32_t signature = 0; std::vector<Batch> batches; };

    void bindVertices(Vertex *vertices);
    void setPlace(Vec3f pos, float scale);
    void setTexture(float su, float sv, float du, float dv);
    void draw(int first, int count);
    void drawNext(CtrTexture *texture, int first, int count, float su, float sv, float du, float dv);
    bool pickLights(Vec3f center, float radius); // Returns whether the same ones as before are used.
    std::vector<const CtrLight *> _lightsInUse;
    bool _chain = false; // Whether the last thing drawn was a model. The next one then needs hardly any commands.
    void freeModel(Model &model);
    static Vertex vertex(Vec3f pos, float u, float v, Vec3f normal);

 private:
    DVLB_s *_shader = nullptr;
    shaderProgram_s _program;
    int _uMvp = -1, _uPlace = -1, _uTexture = -1, _uSun = -1, _uAmbient = -1, _uDiffuse = -1, _uLightPos = -1, _uLightColor = -1, _uLights = -1, _uManyLights = -1;
    std::vector<CtrLight> _lights; // Visible ones. The first one is the torch of the party, if it's on.
    bool _lightsDirty = true;
    C3D_FogLut _fogLut;
    glm::mat4 _view{1};
    float _tanX = 1, _tanY = 1, _near = 4, _far = 16192;

    bool _firstPicture = true;
    uint64_t _buildTicks = 0; // Spent on models since `begin`.
    Vertex *_terrainVertices = nullptr;
    int _terrainCount = 0;
    std::array<Block, BLOCKS * BLOCKS> _blocks;
    std::map<int, Model> _models;

    struct Cached { std::shared_ptr<GraphicsImage> image; CtrTexture *texture; }; // Holding on to the image keeps its address from being reused.
    std::map<std::pair<GraphicsImage *, bool>, Cached> _textures;
    std::vector<std::pair<int, void *>> _oldVertices; // Freed once the GPU can't be using them anymore.
    std::vector<std::pair<int, CtrTexture *>> _oldTextures;
};

glm::mat4 ctrViewMatrix(const CtrCamera &camera);
C3D_Mtx toC3D(const glm::mat4 &mtx);

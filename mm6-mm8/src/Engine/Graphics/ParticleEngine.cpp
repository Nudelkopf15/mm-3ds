#include "Engine/Graphics/ParticleEngine.h"

#include <iterator>

#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Random/Random.h"
#include "Engine/Timer.h"

#include "Utility/Math/TrigLut.h"

#include "Outdoor.h"
#include "Sprites.h"

TrailParticleGenerator trail_particle_generator;
static unsigned firstFree = 0; // All particles before this one are in use.

//----- (00440DF5) --------------------------------------------------------
void TrailParticleGenerator::AddParticle(int x, int y, int z, Color color) {
    TrailParticle &particle = particles[next_particle];
    particle.x = x;
    particle.y = y;
    particle.z = z;
    particle.time_to_live = Duration::randomRealtimeMilliseconds(vrng, 500, 2500);
    particle.time_left = particle.time_to_live;
    particle.color = color;

    next_particle = (next_particle + 1) % std::size(particles);
}

//----- (00440E91) --------------------------------------------------------
void TrailParticleGenerator::GenerateTrailParticles(int x, int y, int z,
                                                    Color color) {
    for (int i = 0, count = 5 + vrng->random(6); i < count; ++i)
        AddParticle(vrng->random(33) + x - 16, vrng->random(33) + y - 16, vrng->random(33) + z, color);
}

//----- (00440F07) --------------------------------------------------------
void TrailParticleGenerator::UpdateParticles() {
    for (unsigned int i = 0; i < 100; ++i) {
        if (particles[i].time_left > 0_ticks) {
            particles[i].x += vrng->random(5) + 4;
            particles[i].y += vrng->random(5) - 2;
            particles[i].z += vrng->random(5) - 2;
            particles[i].time_left -= gameTimer->dt();
        }
    }
}

ParticleEngine::ParticleEngine() {
    ResetParticles();
}

void ParticleEngine::ResetParticles() {
    pParticles.fill({});
    firstFree = 0;
    uStartParticle = PARTICLES_ARRAY_SIZE;
    uEndParticle = 0;
    uTimeElapsed = 0_ticks;
}

void ParticleEngine::AddParticle(Particle_sw *particle) {
#ifdef __3DS__ // With that many around, some more or less don't make a difference.
    if (const unsigned most = firstFree; most > 300 && vrng->random(300) < int(most - 300)) return;
#endif
    if (!animTimer->isPaused()) {
        Particle *freeParticle = nullptr;

        for (int i = firstFree; i < pParticles.size(); i++) {
            firstFree = i;
            if (pParticles[i].type == ParticleType_Invalid) {
                if (i < this->uStartParticle) {
                    this->uStartParticle = i;
                }
                if (i > this->uEndParticle) {
                    this->uEndParticle = i;
                }
                freeParticle = &pParticles[i];
                break;
            }
        }

        if (freeParticle) {
            freeParticle->type = particle->type;
            freeParticle->x = particle->x;
            freeParticle->y = particle->y;
            freeParticle->z = particle->z;
            freeParticle->_x = particle->x;
            freeParticle->_y = particle->y;
            freeParticle->_z = particle->z;
            freeParticle->shift_x = particle->shiftX;
            freeParticle->shift_y = particle->shiftY;
            freeParticle->shift_z = particle->shiftZ;
            freeParticle->uParticleColor = particle->uDiffuse;
            freeParticle->uLightColor_bgr = particle->uDiffuse;
            // v6 = (v4->uType & 4) == 0;
            freeParticle->timeToLive = particle->timeToLive;
            freeParticle->texture = particle->texture;
            freeParticle->paletteID = particle->paletteID;
            freeParticle->particle_size = particle->particle_size;
            if (freeParticle->type & ParticleType_Rotating) {
                freeParticle->rotation_speed = vrng->random(256) - 128;
                freeParticle->angle = vrng->random(TrigLUT.uIntegerDoublePi);
            } else {
                freeParticle->rotation_speed = 0;
                freeParticle->angle = 0;
            }
        }
    }
}

void ParticleEngine::Draw() {
    uTimeElapsed += gameTimer->dt();
    pLines.uNumLines = 0;

    DrawParticles_BLV();
    if (pLines.uNumLines) {
        render->BeginLines2D();
        for (int i = 0; i < pLines.uNumLines; i++)
            render->RasterLine2D(pLines.pLineVertices[i * 2].pos.xy().toInt(),
                                 pLines.pLineVertices[i * 2 + 1].pos.xy().toInt(),
                                 pLines.pLineVertices[i * 2].diffuse,
                                 pLines.pLineVertices[i * 2 + 1].diffuse);
        render->EndLines2D();
    }
}

void ParticleEngine::UpdateParticles() {
    unsigned uCurrentEnd = 0;
    unsigned uCurrentBegin = PARTICLES_ARRAY_SIZE;

    // TODO(captainurist): checking animTimer->isPaused(), then using gameTimer->uTimeElapsed?
    Duration time = !animTimer->isPaused() ? gameTimer->dt() : 0_ticks;

    if (!time) {
        return;
    }

#ifdef __3DS__
    const int ticksInt = time.ticks();
    const float ticks = ticksInt, sixteenth = ticks / 16, moved = ticks / 128;
#endif
    for (unsigned int i = uStartParticle; i <= uEndParticle; ++i) {
        Particle *p = &pParticles[i];

        if (p->type == ParticleType_Invalid) {
            continue;
        }

        if (p->timeToLive <= time) {
            p->timeToLive = 0_ticks;
            p->type = ParticleType_Invalid;
            firstFree = std::min(firstFree, i);
            continue;
        }

        p->timeToLive -= time;

        // Line particle type appear unused
        if (p->type & ParticleType_Line) {
            p->_x = p->x;
            p->_y = p->y;
            p->_z = p->z;
        }

#ifdef __3DS__ // Same as below, without slow conversions and with one random number instead of three.
        if (p->type & ParticleType_Dropping) p->shift_z -= ticks * 5;
        if (p->type & ParticleType_Ascending) {
            unsigned r = vrng->random(125);
            p->x += (int(r % 5) - 2) * sixteenth;
            p->y += (int(r / 5 % 5) - 2) * sixteenth;
            p->z += (int(r / 25) + 4) * sixteenth;
        }
        p->x += moved * p->shift_x; p->y += moved * p->shift_y; p->z += moved * p->shift_z;
        p->angle += ticksInt * p->rotation_speed / 16;
        if (int left = 2 * int(p->timeToLive.ticks()); left >= 255) p->uLightColor_bgr = p->uParticleColor;
        else p->uLightColor_bgr = Color(p->uParticleColor.r * left / 255, p->uParticleColor.g * left / 255, p->uParticleColor.b * left / 255);
        if (i < uCurrentBegin) uCurrentBegin = i;
        if (i > uCurrentEnd) uCurrentEnd = i;
        continue;
#endif
        // Dropping particles drop downward with acceleration
        if (p->type & ParticleType_Dropping) {
            p->shift_z -= time.ticks() * 5.0f;
        }

        // Ascending particles slowly float upward
        if (p->type & ParticleType_Ascending) {
            p->x += (vrng->random(5) - 2) * time.ticks() / 16.0f;
            p->y += (vrng->random(5) - 2) * time.ticks() / 16.0f;
            p->z += (vrng->random(5) + 4) * time.ticks() / 16.0f;
        }

        // v9 = (signed int)(time * p->rotation_speed) / 16;

        // Particle shift with time
        float shift = time.ticks() / 128.0f;
        p->x += shift * p->shift_x;
        p->y += shift * p->shift_y;
        p->z += shift * p->shift_z;

        p->angle += time.ticks() * p->rotation_speed / 16;

        // With time particles become more transparent
        int dissipate_value = 2 * p->timeToLive.ticks();
        if (dissipate_value >= 255) {
            dissipate_value = 255;
        }
        float dissipate_factor = dissipate_value / 255.0f;
        // v10 = (double)v22 * 0.0039215689;
        p->uLightColor_bgr = Color(static_cast<int>(p->uParticleColor.r * dissipate_factor + 0.5f),
                                   static_cast<int>(p->uParticleColor.g * dissipate_factor + 0.5f),
                                   static_cast<int>(p->uParticleColor.b * dissipate_factor + 0.5f));

        if (i < uCurrentBegin) {
           uCurrentBegin = i;
        }
        if (i > uCurrentEnd) {
           uCurrentEnd = i;
        }
    }

    uEndParticle = uCurrentEnd;
    uStartParticle = uCurrentBegin;
}

bool ParticleEngine::ViewProject_TrueIfStillVisible_BLV(unsigned int uParticleID) {
    Particle *pParticle;  // esi@1

    pParticle = &this->pParticles[uParticleID];
    if (pParticle->type == ParticleType_Invalid) return 0;

    Vec3f viewSpace;
    if (!pCamera3D->ViewClip({pParticle->x, pParticle->y, pParticle->z}, &viewSpace)) return false;
    Vec2f projected = pCamera3D->Project(viewSpace);
    pParticle->uScreenSpaceX = projected.x;
    pParticle->uScreenSpaceY = projected.y;
    pParticle->fov_x = pCamera3D->ViewPlaneDistPixels;
    pParticle->screenspace_scale = (pParticle->particle_size) * (pParticle->fov_x) / (viewSpace.x);
    pParticle->view_space_z = viewSpace.x;
    pParticle->view_space_L2 = viewSpace.length();

    return true;
}

void ParticleEngine::DrawParticles_BLV() {
    for (unsigned int i = uStartParticle; i <= uEndParticle; ++i) {
        Particle *p = &pParticles[i];

        if (p->type == ParticleType_Invalid) continue;
        if (!ViewProject_TrueIfStillVisible_BLV(i)) continue;

        // TODO(pskelton): reinstate this guard check
        if (true) {
            /*p->uScreenSpaceX >= pBLVRenderParams->uViewportX &&
            p->uScreenSpaceX < pBLVRenderParams->uViewportZ &&
            p->uScreenSpaceY >= pBLVRenderParams->uViewportY &&
            p->uScreenSpaceY < pBLVRenderParams->uViewportW) { */
            if (p->type & ParticleType_Bitmap || p->type & ParticleType_Sprite || p->type & ParticleType_Diffuse) {
                render->MakeParticleBillboardAndPush(*p);
            } else if (p->type & ParticleType_Line) {  // type doesnt appear to be used
                if (pLines.uNumLines < 100) {
                    pLines.pLineVertices[2 * pLines.uNumLines].pos.x = p->uScreenSpaceX;
                    pLines.pLineVertices[2 * pLines.uNumLines].pos.y = p->uScreenSpaceY;
                    pLines.pLineVertices[2 * pLines.uNumLines].pos.z = 1.0 - 1.0 / (p->view_space_z * 0.061758894);
                    pLines.pLineVertices[2 * pLines.uNumLines].rhw = 1.0;
                    pLines.pLineVertices[2 * pLines.uNumLines].diffuse = p->uLightColor_bgr;
                    pLines.pLineVertices[2 * pLines.uNumLines].texcoord.x = 0.0;
                    pLines.pLineVertices[2 * pLines.uNumLines].texcoord.y = 0.0;

                    pLines.pLineVertices[2 * pLines.uNumLines + 1].pos.x = p->uScreenSpaceZ;  // where is this set?
                    pLines.pLineVertices[2 * pLines.uNumLines + 1].pos.y = p->uScreenSpaceW;
                    pLines.pLineVertices[2 * pLines.uNumLines + 1].pos.z = 1.0 - 1.0 / ((short)p->view_space_z_lineEnd * 0.061758894);
                    pLines.pLineVertices[2 * pLines.uNumLines + 1].rhw = 1.0;
                    pLines.pLineVertices[2 * pLines.uNumLines + 1].diffuse = p->uLightColor_bgr;
                    pLines.pLineVertices[2 * pLines.uNumLines + 1].texcoord.x = 0.0;
                    pLines.pLineVertices[2 * pLines.uNumLines++ + 1].texcoord.y = 0.0;
                }
            }
        }
    }
}


// Shared renderer state that lives in OpenGLRenderer.cpp upstream.
#include <array>
#include <cmath>
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Party.h"
#include "Utility/Math/TrigLut.h"
int uNumBillboardsToDraw;
RenderBillboard pBillboardRenderList[500];
int uNumDecorationsDrawnThisFrame;
int uNumSpritesDrawnThisFrame;
RenderVertexSoft array_73D150[20];
RenderVertexSoft VertexRenderList[50];
void SkyBillboardStruct::CalcSkyFrustumVec(int x1, int y1, int z1, int x2, int y2, int z2) {
    // 6 0 0 0 6 0

    // TODO(pskelton): clean up and move out of here

    float cosz = pCamera3D->_yawRotationCosine;
    float cosx = pCamera3D->_pitchRotationCosine;
    float sinz = pCamera3D->_yawRotationSine;
    float sinx = pCamera3D->_pitchRotationSine;

    // positions all minus ?
    float v11 = cosz * -pCamera3D->vCameraPos.x + sinz * -pCamera3D->vCameraPos.y;
    float v24 = cosz * -pCamera3D->vCameraPos.y - sinz * -pCamera3D->vCameraPos.x;

    // cam position transform
    if (pCamera3D->_viewPitch) {
        this->field_0_party_dir_x = (v11 * cosx) + (-pCamera3D->vCameraPos.z * sinx);
        this->field_4_party_dir_y = v24;
        this->field_8_party_dir_z = (-pCamera3D->vCameraPos.z * cosx) /*-*/ + (v11 * sinx);
    } else {
        this->field_0_party_dir_x = v11;
        this->field_4_party_dir_y = v24;
        this->field_8_party_dir_z = (-pCamera3D->vCameraPos.z);
    }

    // set 1 position transfrom (6 0 0) looks like cam left vector
    if (pCamera3D->_viewPitch) {
        float v17 = (x1 * cosz) + (y1 * sinz);

        this->CamVecLeft_Y = (v17 * cosx) + (z1 * sinx); // dz
        this->CamVecLeft_X = (y1 * cosz) - (x1 * sinz); // dx
        this->CamVecLeft_Z = (z1 * cosx) /*-*/ + (v17 * sinx); // dy
    } else {
        this->CamVecLeft_Y = (x1 * cosz) + (y1 * sinz); // dz
        this->CamVecLeft_X = (y1 * cosz) - (x1 * sinz); // dx
        this->CamVecLeft_Z = static_cast<float>(z1); // dy
    }

    // set 2 position transfrom (0 1 0) looks like cam front vector
    if (pCamera3D->_viewPitch) {
        float v19 = (x2 * cosz) + (y2 * sinz);

        this->CamVecFront_Y = (v19 * cosx) + (z2 * sinx); // dz
        this->CamVecFront_X = (y2 * cosz) - (x2 * sinz); // dx
        this->CamVecFront_Z = (z2 * cosx) /*-*/ + (v19 * sinx); // dy
    } else {
        this->CamVecFront_Y = (x2 * cosz) + (y2 * sinz); // dz
        this->CamVecFront_X = (y2 * cosz) - (x2 * sinz); // dx
        this->CamVecFront_Z = static_cast<float>(z2); // dy
    }

    this->CamLeftDot =
        (this->CamVecLeft_X * this->field_0_party_dir_x) +
        (this->CamVecLeft_Y * this->field_4_party_dir_y) +
        (this->CamVecLeft_Z * this->field_8_party_dir_z);
    this->CamFrontDot =
        (this->CamVecFront_X * this->field_0_party_dir_x) +
        (this->CamVecFront_Y * this->field_4_party_dir_y) +
        (this->CamVecFront_Z * this->field_8_party_dir_z);
}

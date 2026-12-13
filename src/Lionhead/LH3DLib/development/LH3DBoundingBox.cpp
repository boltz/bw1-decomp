#include "LH3DBoundingBox.h"

#include "LH3DObject.h" /* For LH3DObject */
#include "LH3DP3.h"     /* For LH3DP3 */
#include "LH3DTech.h"   /* For LH3DTech */

bool32_t LH3DBoundingBox::CheckRegionOnScreen(LH3DObject* object)
{
#ifndef VERSION_BW1W100
	if (LH3DTech::g_b_P3)
	{
		return LH3DP3::CheckRegionOnScreenWrapper(this, object);
	}
#endif

	const float worldRadius = DiagonalLength * object->scale;
	LH3DObject::g_last_selected_box = false;
	LH3DObject::g_b_last_on_screen = false;

	const LHPoint worldCentre = object->matrix * centre;
	const LHPoint clippingCentre = LH3DTech::g_world_to_clipping * worldCentre;
	LH3DObject::g_last_distance = clippingCentre.z;
	if (clippingCentre.z + worldRadius < LH3DTech::g_info_transform.NearClip)
	{
		goto offScreen;
	}

	{
		LHPoint offset = object->matrix.GetPos() - LH3DTech::g_camera.pos;
		if (offset * offset < worldRadius * worldRadius)
		{
			object->SetNeedClipping(true);
			LH3DObject::g_b_last_on_screen = true;
			LH3DObject::g_last_selected_box = true;
			LH3DObject::g_last_radius = worldRadius;
			return true;
		}

		float invZ = 1.0f / clippingCentre.z;
		LH3DObject::g_last_radius = worldRadius;
		Point2D screenCentre;
		screenCentre.x = (clippingCentre.x * invZ + 1.0f) * LH3DTech::g_info_transform.HalfRes.x;
		screenCentre.y = (1.0f - clippingCentre.y * invZ) * LH3DTech::g_info_transform.HalfRes.y;
		float       width = (float)LH3DTech::g_info_transform.resolution.x;
		const float screenRadius = worldRadius * invZ * LH3DTech::g_info_transform.NearClip * width * 0.5f /
		                           LH3DTech::g_meter_width_screen_on_2;

		const float right = screenCentre.x + screenRadius;
		if (!(right >= 0.0f))
		{
			goto offScreen;
		}

		const float left = screenCentre.x - screenRadius;
		if (!(left <= width))
		{
			goto offScreen;
		}

		const float bottom = screenCentre.y + screenRadius;
		if (!(bottom >= 0.0f))
		{
			goto offScreen;
		}

		const float top = screenCentre.y - screenRadius;
		const float height = (float)LH3DTech::g_info_transform.resolution.y;
		if (top <= height)
		{
			LH3DObject::g_b_last_on_screen = true;
			const float selectX = (float)LH3DObject::g_selected_px - screenCentre.x;
			const float selectY = (float)LH3DObject::g_selected_py - screenCentre.y;
			if (selectX * selectX + selectY * selectY < screenRadius * screenRadius)
			{
				LH3DObject::g_last_selected_box = true;
			}

			const bool32_t fullyInsideScreen = left > 0.0f && right < width && top > 0.0f && bottom < height;
			object->SetNeedClipping(!fullyInsideScreen);
			return true;
		}
	}

offScreen:
	return false;
}

/*
** r_canvastexture.cpp
**
** Maintenance data for camera textures
**
**---------------------------------------------------------------------------
**
** Copyright 2004-2016 Marisa Heit
** Copyright 2006-2018 Christoph Oelckers
** Copyright 2017-2025 GZDoom Maintainers and Contributors
** Copyright 2025-2026 UZDoom Maintainers and Contributors
**
** SPDX-License-Identifier: GPL-3.0-or-later
**
**---------------------------------------------------------------------------
**
** Code written prior to 2026 is also licensed under:
**
** SPDX-License-Identifier: BSD-3-Clause
**
**---------------------------------------------------------------------------
**
*/

#include "actor.h"
#include "r_canvastexture.h"
#include "g_levellocals.h"
#include "serializer.h"
#include "serialize_obj.h"
#include "texturemanager.h"

//==========================================================================
//
// FCanvasTextureInfo :: Add
//
// Assigns a camera to a canvas texture.
//
//==========================================================================

void FCanvasTextureInfo::Add (AActor *viewpoint, FTextureID picnum, double fov, bool mirrorMainView,
	double mirrorHeight, double mirrorZOffset, double mirrorPitchOffset)
{
	FCanvasTexture *texture;

	if (!picnum.isValid())
	{
		return;
	}
	auto gt = TexMan.GetGameTexture(picnum);
	texture = static_cast<FCanvasTexture *>(gt->GetTexture());
	if (!texture->bHasCanvas)
	{
		Printf ("%s is not a valid target for a camera\n", gt->GetName().GetChars());
		return;
	}

	// Is this texture already assigned to a camera?
	unsigned index = List.FindEx([=](auto &entry) { return entry.Texture == texture; });
	if (index < List.Size())
	{
		auto probe = &List[index];
		// Yes, change its assignment to this new camera
		if (probe->Viewpoint != viewpoint || probe->FOV != fov ||
			probe->MirrorMainView != mirrorMainView || probe->MirrorHeight != mirrorHeight)
		{
			texture->bFirstUpdate = true;
		}
		probe->Viewpoint = viewpoint;
		probe->FOV = fov;
		probe->MirrorMainView = mirrorMainView;
		probe->MirrorHeight = mirrorHeight;
		probe->MirrorZOffset = mirrorZOffset;
		probe->MirrorPitchOffset = mirrorPitchOffset;
		return;
	}
	// No, create a new assignment
	auto probe = &List[List.Reserve(1)];
	probe->Viewpoint = viewpoint;
	probe->Texture = texture;
	probe->PicNum = picnum;
	probe->FOV = fov;
	probe->MirrorMainView = mirrorMainView;
	probe->MirrorHeight = mirrorHeight;
	probe->MirrorZOffset = mirrorZOffset;
	probe->MirrorPitchOffset = mirrorPitchOffset;
	texture->bFirstUpdate = true;
}

//==========================================================================
//
// SetCameraToTexture
//
// [ZZ] expose this to ZScript
//
//==========================================================================

static void SetCameraToTextureInternal(AActor *viewpoint, const FString &texturename, double fov,
	bool mirrorMainView, double mirrorHeight, double mirrorZOffset, double mirrorPitchOffset)
{
	FTextureID textureid = TexMan.CheckForTexture(texturename.GetChars(), ETextureType::Wall, FTextureManager::TEXMAN_Overridable);
	if (textureid.isValid())
	{
		// Only proceed if the texture actually has a canvas.
		auto tex = TexMan.GetGameTexture(textureid);
		if (tex && tex->isHardwareCanvas()) // Q: how to deal with the software renderer here?
		{
			viewpoint->Level->canvasTextureInfo.Add(viewpoint, textureid, fov, mirrorMainView,
				mirrorHeight, mirrorZOffset, mirrorPitchOffset);
		}
	}
}

void SetCameraToTexture(AActor *viewpoint, const FString &texturename, double fov)
{
	SetCameraToTextureInternal(viewpoint, texturename, fov, false, 0.0, 0.0, 0.0);
}

void SetCameraToTextureMirrorView(AActor *viewpoint, const FString &texturename, double fov,
	double mirrorHeight, double mirrorZOffset, double mirrorPitchOffset)
{
	SetCameraToTextureInternal(viewpoint, texturename, fov, true, mirrorHeight, mirrorZOffset, mirrorPitchOffset);
}

//==========================================================================
//
// FCanvasTextureInfo :: UpdateAll
//
// Updates all canvas textures that were visible in the last frame.
//
//==========================================================================

void FCanvasTextureInfo::UpdateAll(std::function<void(const FCanvasTextureEntry &)> callback)
{
	for (auto &probe : List)
	{
		if (probe.Viewpoint != nullptr && probe.Texture->bNeedsUpdate)
		{
			callback(probe);
		}
	}
}

//==========================================================================
//
// FCanvasTextureInfo :: EmptyList
//
// Removes all camera->texture assignments.
//
//==========================================================================

void FCanvasTextureInfo::EmptyList ()
{
	List.Clear();
}

//==========================================================================
//
// FCanvasTextureInfo :: Serialize
//
// Reads or writes the current set of mappings in an archive.
//
//==========================================================================

void FCanvasTextureInfo::Serialize(FSerializer &arc)
{
	if (arc.isWriting())
	{
		if (List.Size() > 0)
		{
			if (arc.BeginArray("canvastextures"))
			{
				for (auto &probe : List)
				{
					if (probe.Texture != nullptr && probe.Viewpoint != nullptr)
					{
						if (arc.BeginObject(nullptr))
						{
							arc("viewpoint", probe.Viewpoint)
								("fov", probe.FOV)
								("texture", probe.PicNum)
								("mirrorMainView", probe.MirrorMainView)
								("mirrorHeight", probe.MirrorHeight)
								("mirrorZOffset", probe.MirrorZOffset)
								("mirrorPitchOffset", probe.MirrorPitchOffset)
								.EndObject();
						}
					}
				}
				arc.EndArray();
			}
		}
	}
	else
	{
		if (arc.BeginArray("canvastextures"))
		{
			AActor *viewpoint = nullptr;
			double fov;
			FTextureID picnum;
			while (arc.BeginObject(nullptr))
			{
				bool mirrorMainView = false;
				double mirrorHeight = 0.0;
				double mirrorZOffset = 0.0;
				double mirrorPitchOffset = 0.0;
				arc("viewpoint", viewpoint)
					("fov", fov)
					("texture", picnum)
					("mirrorMainView", mirrorMainView)
					("mirrorHeight", mirrorHeight)
					("mirrorZOffset", mirrorZOffset)
					("mirrorPitchOffset", mirrorPitchOffset)
					.EndObject();
				Add(viewpoint, picnum, fov, mirrorMainView, mirrorHeight, mirrorZOffset, mirrorPitchOffset);
			}
			arc.EndArray();
		}
	}
}

//==========================================================================
//
// FCanvasTextureInfo :: Mark
//
// Marks all viewpoints in the list for the collector.
//
//==========================================================================

void FCanvasTextureInfo::Mark()
{
	for (auto & info : List)
	{
		GC::Mark(info.Viewpoint);
	}
}

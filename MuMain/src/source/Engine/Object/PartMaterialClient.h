// Purpose: gather the legacy client interfaces used by material recipes.
// Entry points: BMD, OBJECT, render flags and effect APIs.
// Collaborators: material families and the isolated test draw sink.
// Invariant: production uses the stock client ABI.

#pragma once

#include "stdafx.h"

#include "Engine/Object/ZzzObject.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzInterface.h"
#include "Core/Globals/_TextureIndex.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Render/Effects/ZzzEffect.h"
#include "Scenes/MainScene.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Social/MonkSystem.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "World/MapInfra/MapManager.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "GameLogic/Events/w_CursedTemple.h"

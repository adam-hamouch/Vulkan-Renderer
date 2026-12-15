#include "Resources/ResourcesManager.h"

ResourcesManager::ResourcesManager(IRHI* rhi, IDevice* device)
    : context{ rhi, device, this }
{
}

ResourcesManager::~ResourcesManager()
{
    Clear();
}

void ResourcesManager::UnloadUnused()
{
    materials.UnloadUnused(); // avant les textures : un materiau garde ses textures
    meshes.UnloadUnused();
    textures.UnloadUnused();
    shaders.UnloadUnused();
    models.UnloadUnused();
}

void ResourcesManager::Clear()
{
    materials.Clear(); // avant les textures : un materiau garde ses textures
    meshes.Clear();
    textures.Clear();
    shaders.Clear();
    models.Clear();
}

#pragma once
#include <memory>

#include "RHI/IMaterial.h"
#include "RHI/RHI.h"
#include "RHI/IShader.h"

class ResourcesManager;

struct LoadingContext
{
    IRHI*    rhi    = nullptr;
    IDevice* device = nullptr;
    ResourcesManager* resourcesManager = nullptr;
};

template<typename T> struct Loader;

template<> struct Loader<ITexture>
{
    static std::shared_ptr<ITexture> Load(const char* filePath, const LoadingContext& context);
};

template<> struct Loader<IModel>
{
    static std::shared_ptr<IModel> Load(const char* filePath, const LoadingContext& context);
};

template<> struct Loader<IShader>
{
    static std::shared_ptr<IShader> Load(const char* filePath, const LoadingContext& context, ShaderStage stage);
};

template<> struct Loader<IMesh>
{
    static std::shared_ptr<IMesh> Load(const char* filePath, const LoadingContext& context);
};

template<> struct Loader<IMaterial>
{
    static std::shared_ptr<IMaterial> Load(const char* filePath, const LoadingContext& context, MaterialDesc desc);
};


#include "Resources/ResourceLoader.h"

#include "RHI/ITexture.h"
#include "RHI/IModel.h"
#include "RHI/IMesh.h"

template<typename T>
static std::shared_ptr<T> MakeShared(T* resource, IRHI* rhi)
{
    return std::shared_ptr<T>(resource, [rhi](T* r) { rhi->Destroy(r); });
}

std::shared_ptr<ITexture> Loader<ITexture>::Load(const char* filePath, const LoadingContext& context)
{
    std::shared_ptr<ITexture> texture = MakeShared(context.rhi->CreateTexture(), context.rhi);
    texture->Load(filePath, context.device);
    return texture;
}

std::shared_ptr<IModel> Loader<IModel>::Load(const char* filePath, const LoadingContext& context)
{
    std::shared_ptr<IModel> model = MakeShared(context.rhi->CreateModel(), context.rhi);
    model->Load(filePath);
    return model;
}

std::shared_ptr<IShader> Loader<IShader>::Load(const char* filePath, const LoadingContext& context, ShaderStage stage)
{
    std::shared_ptr<IShader> shader = MakeShared(context.rhi->CreateShader(), context.rhi);
    shader->Create({ filePath, stage }, context.device);
    return shader;
}

std::shared_ptr<IMesh> Loader<IMesh>::Load(const char* filePath, const LoadingContext& context)
{
    std::shared_ptr<IMesh> mesh = MakeShared(context.rhi->CreateMesh(), context.rhi);
    mesh->Create(context.device, filePath, context.resourcesManager);
    return mesh;
}

std::shared_ptr<IMaterial> Loader<IMaterial>::Load(const char* name, const LoadingContext& context, MaterialDesc desc)
{
    std::shared_ptr<IMaterial> material = MakeShared(context.rhi->CreateMaterial(), context.rhi);
    material->Create(name, context.device, desc);
    return material;
}

#pragma once
#include <memory>
#include <vector>
#include <string>

class ITexture;
class ISampler;
class IPipeline;
class ICommandList;
class IBuffer;
class IDevice;

struct MaterialDesc
{
    std::shared_ptr<ITexture> albedo;
    std::shared_ptr<ITexture> normal;

    ISampler*  sampler   = nullptr;
    IPipeline* pipeline  = nullptr;

    std::vector<IBuffer*> uniformBuffers;
};

class IMaterial
{
public:
    virtual ~IMaterial() = default;

    virtual void Create(std::string name, IDevice* device, MaterialDesc desc) = 0;
    virtual void Destroy() = 0;
    virtual void Bind(ICommandList* cmdList) = 0;
    
    std::string materialName;

protected:
    MaterialDesc materialDesc;
};

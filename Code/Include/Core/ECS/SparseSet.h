#pragma once

#include <cassert>
#include <vector>
#include "Entity.h"

class ISparseSet
{
public:
    virtual ~ISparseSet() = default;
    virtual void OnEntityDestroyed(Entity e) = 0;
};

template<typename T>
class SparseSet : public ISparseSet
{
public:
    static constexpr uint32_t INVALID = UINT32_MAX;
    
    void Add(Entity e, T component)
    {
        if (e.index >= sparse.size())
            sparse.resize(e.index + 1, INVALID);
        
        assert(!Has(e));
        
        sparse[e.index] = dense.size();
        dense.push_back(e); 
        values.push_back(std::move(component));
    }
    
    void Remove(Entity e)
    {
        assert(Has(e));
        uint32_t index = sparse[e.index];
        uint32_t lastIndex = static_cast<uint32_t>(dense.size() - 1);
        
        if (index != lastIndex)
        {
            dense[index] = dense[lastIndex];
            values[index] = std::move(values[lastIndex]);
            sparse[dense[index].index] = index;
        }
        
        dense.pop_back();
        values.pop_back();
        sparse[e.index] = INVALID;
    }


    T& GetComponent(Entity e)
    {
        assert(Has(e));
        uint32_t index = sparse[e.index];
        return values[index];
    }
    
    bool Has(Entity e) const
    {
        return e.index < sparse.size() && sparse[e.index] != INVALID;
    }
    
    void OnEntityDestroyed(Entity e) override
    {
        if (Has(e))
            Remove(e);
    }

    const std::vector<Entity>& Entities() const { return dense; }
    std::vector<T>&            Values()         { return values; }
private :
    
    std::vector<uint32_t> sparse;   
    std::vector<Entity> dense;    
    std::vector<T> values;  
};

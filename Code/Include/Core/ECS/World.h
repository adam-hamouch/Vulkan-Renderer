#pragma once
#include <algorithm>
#include <typeindex>
#include <memory>
#include <unordered_map>
#include <vector>
#include "Entity.h" 
#include "SparseSet.h" 

struct World
{
    Entity Create() 
    {
        Entity entity;
        
        if (!freelist.empty()) // get an index on free list
        {
            entity.index = freelist.back();
            freelist.pop_back();
        } 
        else 
        {
            entity.index = static_cast<uint32_t>(generations.size()); // create a new entity with a new index
            generations.push_back(0);
        }
        
        entity.generation = generations[entity.index];

        return entity;
    }
    
    void Destroy(Entity e)
    {
        if (!IsAlive(e))
            return;
        
        generations[e.index]++; // increase generation 
        freelist.push_back(e.index);
        
        for (auto& [type, set] : components) // notify all componentswhen entity is destroyed
        {
            set->OnEntityDestroyed(e);
        }
    }
    
    template<typename First, typename... Rest, typename Func>
    void Each(Func&& func)
    {
        auto& first = GetSet<First>(); // get first component type as iterator
        
        for (int i = 0; i < first.Entities().size(); i++) // for all entities which has this component ...
        {
            Entity e = first.Entities()[i];
            if ((GetSet<Rest>().Has(e) && ...)) // This entity has a component of other types ?
                func(e, first.Values()[i], GetSet<Rest>().GetComponent(e)...); // if true execute the referenced lambda
        }
    }
    
    template<typename T>
    void Add(Entity e, T component)
    {
        if (!IsAlive(e))
            return;
        
        GetSet<T>().Add(e, std::move(component));
    }
    
    template<typename T>
    T& Get(Entity e)
    {
        assert(IsAlive(e));
        
        return GetSet<T>().GetComponent(e);
    }
    
    template<typename T>
    bool Has(Entity e)
    {
        if (!IsAlive(e))
            return false;
        
        return GetSet<T>().Has(e);
    }
    
    template<typename T>
    void Remove(Entity e)
    {
        if (!IsAlive(e))
            return;
        
        GetSet<T>().Remove(e);
    }
    
    void Clear()
    {
        components.clear(); // libere tous les composants (et leurs shared_ptr)
        generations.clear();
        freelist.clear();
    }

    // Liste de toutes les entites vivantes (utilisee par l'editeur pour la hierarchie)
    std::vector<Entity> GetEntities() const
    {
        std::vector<Entity> result;
        result.reserve(generations.size());
        for (uint32_t i = 0; i < generations.size(); i++)
        {
            if (std::find(freelist.begin(), freelist.end(), i) == freelist.end())
                result.push_back(Entity{ i, generations[i] });
        }
        return result;
    }

    bool IsAlive(Entity e)
    {
        return e.generation == generations[e.index];
    }
    
private:
    template<typename T>
    SparseSet<T>& GetSet()
    {
        auto& set = components[typeid(T)];
        if (!set)
            set = std::make_unique<SparseSet<T>>();
        return *static_cast<SparseSet<T>*>(set.get());
    }
    
    std::vector<uint32_t> freelist;
    std::vector<uint32_t> generations;
    
     std::unordered_map<std::type_index, std::unique_ptr<ISparseSet>>  components;
};

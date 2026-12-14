#pragma once
#include <cstdint>
#include <functional>

struct Entity
{
    uint32_t index = 0;
    uint32_t generation = 0;
    
    bool operator==(const Entity& other) const 
    {
        return index == other.index && generation == other.generation;
    }
};

template<> struct std::hash<Entity> {                                                                                                                                                                 
    size_t operator()(const Entity& e) const noexcept { return e.index; }                                                                                                                             
};                       
#pragma once
#include <array>
#include <cstddef>
#include <optional>
namespace ljeq {
// Bounded, UI-thread-only snapshots; no audio-thread ownership or allocations.
template<class T,std::size_t Capacity=64> class EditHistory {
    static_assert(Capacity>0);
    struct Stack {
        std::array<T,Capacity> data{};std::size_t size=0;
        void push(const T& value){
            if(size==Capacity){for(std::size_t i=1;i<size;++i)data[i-1]=data[i];--size;}
            data[size++]=value;
        }
        std::optional<T> pop(){if(!size)return {};return data[--size];}
    } past,future;
public:
    void record(const T& before){past.push(before);future.size=0;}
    bool can_undo()const{return past.size!=0;}
    bool can_redo()const{return future.size!=0;}
    std::optional<T> undo(const T& current){auto value=past.pop();if(value)future.push(current);return value;}
    std::optional<T> redo(const T& current){auto value=future.pop();if(value)past.push(current);return value;}
};
}

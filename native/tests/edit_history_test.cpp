#include <ljeq/edit_history.hpp>
#include <stdexcept>
#include <iostream>
void check(bool value){if(!value)throw std::runtime_error("edit history regression");}
int main(){
    ljeq::EditHistory<int,3> h;
    check(!h.undo(0)&&!h.redo(0));
    for(int i=0;i<5;++i)h.record(i);
    check(h.undo(5)==4);check(h.undo(4)==3);check(h.undo(3)==2);check(!h.undo(2));
    check(h.redo(2)==3);check(h.redo(3)==4);check(h.redo(4)==5);check(!h.redo(5));
    check(h.undo(5)==4);h.record(4);check(!h.can_redo());check(h.undo(10)==4);check(h.redo(4)==10);
    std::cout<<"OK: empty, bounded eviction, undo/redo, and branching\n";
}

#include <ljeq/recovery_budget.hpp>
#include <stdexcept>
using namespace ljeq;
void check(bool v){if(!v)throw std::runtime_error("recovery budget");}
int main(){
    RecoveryBudget b;check(b.allowed(0));
    b.failure(10);check(!b.allowed(1009)&&b.allowed(1010));
    b.failure(1010);check(!b.allowed(3009)&&b.allowed(3010));
    b.failure(3010);check(!b.allowed(7009)&&b.allowed(7010));
    b.failure(7010);check(b.exhausted()&&!b.allowed(UINT64_MAX));
    b.reset();check(b.allowed(0));
}

#include <ljeq/recovery_budget.hpp>
#include <stdexcept>
#include <initializer_list>
using namespace ljeq;
void check(bool v){if(!v)throw std::runtime_error("recovery budget");}
int main(){
    RecoveryBudget b;check(b.allowed(0)&&b.failures()==0&&b.wait_ms(0)==0);
    b.failure(10);check(!b.allowed(1009)&&b.allowed(1010));
    check(b.failures()==1&&b.wait_ms(10)==1000&&b.wait_ms(1009)==1&&b.wait_ms(1010)==0);
    b.failure(1010);check(!b.allowed(3009)&&b.allowed(3010));
    b.failure(3010);check(!b.allowed(7009)&&b.allowed(7010));
    b.failure(7010);check(b.exhausted()&&!b.allowed(UINT64_MAX));
    check(b.failures()==RecoveryBudget::max_attempts&&b.wait_ms(7010)==0);
    b.reset();check(b.allowed(0)&&b.failures()==0&&b.wait_ms(0)==0);
    b.failure(UINT64_MAX-1);check(b.wait_ms(UINT64_MAX-1)==1&&b.allowed(UINT64_MAX));
    MonitorRetry retry;
    for(unsigned expected:{100u,200u,400u,800u,1600u,2000u,2000u})check(retry.delay_ms(false,false,0)==expected);
    check(retry.delay_ms(false,false,3000)==100);
    check(retry.delay_ms(true,false,20)==1000);
    check(retry.delay_ms(false,true,0)==0);
    check(retry.delay_ms(false,false,0)==100);
    MonitorRetry failures;
    for(unsigned expected:{1000u,1000u,1000u,1000u,1600u,2000u,2000u})check(failures.delay_ms(true,false,0)==expected);
    check(failures.delay_ms(true,false,3000)==1000);

}

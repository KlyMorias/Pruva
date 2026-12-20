/* We do not have host TLS. GCC's freestanding global guard is initialized
 * once, before kmain calls code that can retain protected stack frames. */
#include "io.h"
#include "vault.h"
uintptr_t __stack_chk_guard;
__attribute__((no_stack_protector)) void guard_init(void){
    u64 value;
    if(!hardware_entropy(&value,sizeof value))value=tsc()^(u64)&__stack_chk_guard;
    value&=~255ull;
    __stack_chk_guard=value?value:0x9a61730f530a9c00ull;
}
__attribute__((no_stack_protector)) NORETURN void __stack_chk_fail(void){
    panic("Kernel stack integrity");
}

#include "../repository/repository.h"
#include "checkout.h"

bool jit_checkout(std::string hash){
    checkout_jit(hash);
    return true;
}
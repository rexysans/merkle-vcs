#include <string>
#include "hash_object.h"
#include "../repository/repository.h"

std::string hashObject(std::string& path){


    std::string hashObject = computeHashLogic(path);
    return hashObject;
}
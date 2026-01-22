#include <string>
#include "read_object.h"
#include "../repository/repository.h"

bool readObject(std::string& hash){

    catFile(hash);
    return true;
}


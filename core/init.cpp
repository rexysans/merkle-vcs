#include "init.h"
#include "../repository/repository.h"

bool initializeGit()
{

    if (repositoryExists())
    {
        return false;
    }
    return createRepository();
}

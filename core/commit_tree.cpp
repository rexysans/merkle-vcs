#include "commit_tree.h"
#include "../repository/repository.h"
bool toCommitTree(std::string hash,std::string message){

    commitTree(hash,message);
    return true;
}
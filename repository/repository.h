#ifndef REPOSITORY_H
#define REPOSITORY_H

#include <string>
#include <openssl/sha.h>

bool repositoryExists();
bool createRepository();
std::string computeHashLogic(const std::string &filename);
bool catFile(const std::string &hash);
bool addFile(const std::string &filePath);
bool writeTree();
bool commitTree(std::string hash, std::string message);
bool getLog();
bool gitOnelineLog();
bool checkout_jit(std::string commit_hash);
bool status();

#endif

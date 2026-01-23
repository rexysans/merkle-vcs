#include <string>
#include <iostream>
#include "../../core/init.h"
#include "../../core/hash_object.h"
#include "../../core/read_object.h"
#include "../../core/add_file.h"
#include "../../core/write_tree.h"
#include "../../core/commit_tree.h"
#include "../../core/get_log.h"
#include "../../core/oneline_log.h"
#include "../../core/checkout.h"
#include "../../core/status.h"

int main(int argc, char *argv[])
{

    if (argc < 2)
    {
        std::cout << "Usage: jit <command>\n";
        return 1;
    }

    else
    {
        std::string cmd = argv[1];

        if (cmd == "init")
        {
            bool status = initializeGit();
            if (status)
            {
                std::cout << "Jit Repository initialized" << std::endl;
                return 1;
            }
            else
            {

                std::cout << "Repository already initialized" << std::endl;
                return 1;
            }
        }
        else if (cmd == "hash-object")
        {

            if (argc < 3)
            {
                std::cout << "Usage: jit <command>\n";
                return 1;
            }
            else
            {
                std::string filename = argv[2];
                std::string hash = hashObject(filename);

                std::cout << hash << std::endl;

                return 0;
            }
        }
        else if (cmd == "cat-file")
        {
            if (argc < 3)
            {
                std::cout << "Usage: jit <command>\n";
                return 1;
            }
            else
            {
                std::string hash = argv[2];
                bool objectStatus = readObject(hash);

                return 0;
            }
        }

        else if (cmd == "add")
        {
            if (argc < 3)
            {
                std::cout << "Usage: jit add <file>...\n";
                return 0;
            }

            // Support: jit add file1 file2 file3
            for (int i = 2; i < argc; i++)
            {
                std::string target = argv[i];

                if (target == ".")
                {
                    addPath(".");
                }
                else
                {
                    addPath(target); // works for both file and dir
                }
            }

            return 1;
        }
        else if (cmd == "write-tree")
        {

            bool writeStatus = writeAtree();
            return 1;
        }

        else if (cmd == "commit")
        {
            if (argc < 3)
            {
                std::cerr << "usage: jit commit <tree> [-m message]\n";
                return 1;
            }

            std::string hash = argv[2];
            std::string message;

            if (argc >= 5 && std::string(argv[3]) == "-m")
            {
                message = argv[4];
            }

            toCommitTree(hash, message);
        }

        else if (cmd == "log")
        {
            bool oneline = false;

            for (int i = 2; i < argc; i++)
            {
                if (std::string(argv[i]) == "--oneline")
                    oneline = true;
            }

            if (oneline)
            {
                jitOnelineLog();
            }
            else
            {
                jitLog();
            }

            return 1;
        }

        else if (cmd == "checkout")
        {
            if (argc < 3)
            {
                std::cout << "Usage: jit <command>\n";
                return 1;
            }
            else
            {
                std::string hash = argv[2];

                jit_checkout(hash);
                return 0;
            }
        }
        else if (cmd == "status")
        {
            checkStatus();
            return 0;
        }

        else
        {

            std::cout << "Error: Not a valid jit command" << std::endl;

            return 0;
        }
    }
}

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sys/stat.h>
#include <string>
#include <stdexcept>
#include <openssl/sha.h>
#include <vector>
#include <map>
#include <set>
#include <zlib.h>
#include <algorithm>
#include "repository.h"

bool repositoryExists()
{

    return std::filesystem::exists(".jit");
}

bool createRepository()
{
    try
    {

        std::filesystem::path git_dir = ".jit";
        std::filesystem::path objects = git_dir / "objects";
        std::filesystem::path heads = git_dir / "refs" / "heads";
        std::filesystem::path head_file = git_dir / "HEAD";

        // Git semantic check FIRST
        if (std::filesystem::exists(git_dir))
            return false; // repo already exists

        // Create directories

        if (!std::filesystem::create_directory(git_dir))
            return false;

        std::filesystem::create_directories(objects);
        std::filesystem::create_directories(heads);

        // Create HEAD file with correct content

        std::ofstream head(head_file);
        if (!head.is_open())
            return false;

        head << "ref: refs/heads/master\n";
        head.close();

        return true;
    }
    catch (const std::exception &e)
    {
        return false;
    }
}

std::string sha1(const std::vector<uint8_t> &data)
{
    unsigned char digest[SHA_DIGEST_LENGTH];

    SHA1(data.data(), data.size(), digest);

    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (unsigned char b : digest)
        oss << std::setw(2) << (int)b;

    return oss.str();
}

// --- COMPRESSION FUNCTION ---
std::vector<uint8_t> compress_buffer(const std::vector<uint8_t> &input)
{
    uLong srcLen = input.size();
    uLong destLen = compressBound(srcLen);

    std::vector<uint8_t> output(destLen);

    int res = compress(output.data(), &destLen, input.data(), srcLen);
    if (res != Z_OK)
        throw std::runtime_error("zlib compression failed");

    output.resize(destLen);
    return output;
}

// --- DECOMPRESSION FUNCTION ---
std::vector<uint8_t> decompress_buffer(const std::vector<uint8_t> &input)
{
    z_stream zs{};
    zs.next_in = const_cast<Bytef *>(input.data());
    zs.avail_in = input.size();

    if (inflateInit(&zs) != Z_OK)
        throw std::runtime_error("inflateInit failed");

    std::vector<uint8_t> output;
    uint8_t temp[4096];

    int ret;
    do
    {
        zs.next_out = temp;
        zs.avail_out = sizeof(temp);

        ret = inflate(&zs, 0);

        if (ret != Z_OK && ret != Z_STREAM_END)
        {
            inflateEnd(&zs);
            throw std::runtime_error("inflate failed");
        }

        output.insert(output.end(), temp, temp + (sizeof(temp) - zs.avail_out));
    } while (ret != Z_STREAM_END);

    inflateEnd(&zs);
    return output;
}

std::vector<uint8_t> build_blob(const std::vector<uint8_t> &fileData)
{
    std::string header = "blob " + std::to_string(fileData.size());

    std::vector<uint8_t> blob;
    blob.insert(blob.end(), header.begin(), header.end());
    blob.push_back(0); // NULL byte
    blob.insert(blob.end(), fileData.begin(), fileData.end());

    return blob;
}

std::string computeHashLogic(const std::string &filename)
{
    std::ifstream file(filename, std::ios::binary);
    if (!file)
        return "";

    std::vector<uint8_t> fileData{
        std::istreambuf_iterator<char>(file),
        std::istreambuf_iterator<char>()};

    // build raw blob
    std::vector<uint8_t> blob = build_blob(fileData);

    // hash raw blob
    std::string hash = sha1(blob);

    // compress raw blob
    std::vector<uint8_t> compressed = compress_buffer(blob);

    // build object path
    std::filesystem::path folder = ".jit/objects/" + hash.substr(0, 2);
    std::filesystem::path path = folder / hash.substr(2);

    std::filesystem::create_directories(folder);

    // Object already exists → immutable → do nothing
    if (std::filesystem::exists(path))
        return hash;

    // write compressed bytes
    std::ofstream out(path, std::ios::binary);
    if (!out)
        return hash;

    out.write(reinterpret_cast<char *>(compressed.data()), compressed.size());

    return hash;
}

bool catFile(const std::string &hash)
{

    try
    {

        // std::cout << "Read Object for hash: " << hash << std::endl;

        std::string file_name = ".jit/objects/" + hash.substr(0, 2) + "/" + hash.substr(2);
        if (!std::filesystem::exists(file_name))
        {
            std::cout << "error" << std::endl;
            return false;
        }
        else
        {
            std::ifstream file(file_name, std::ios::binary);
            if (!file)
                throw std::runtime_error("cannot open object file");

            std::vector<uint8_t> data{
                std::istreambuf_iterator<char>(file),
                std::istreambuf_iterator<char>()};

            std::vector<uint8_t> decompressedData = decompress_buffer(data);

            auto it = std::find(decompressedData.begin(), decompressedData.end(), '\0');

            if (it != decompressedData.end())
            {
                // Start from 'it + 1' to skip the null byte itself
                for (auto i = it + 1; i != decompressedData.end(); ++i)
                {
                    std::cout << *i;
                }
            }
            std::cout << std::endl;
            return true;
        }
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return false;
    }
}

std::string get_git_mode(const std::string &path)
{
    struct stat st;

    // Use lstat to handle symlinks correctly
    if (lstat(path.c_str(), &st) != 0)
    {
        throw std::runtime_error("Could not stat file: " + path);
    }

    if (S_ISDIR(st.st_mode))
    {
        return "040000"; // Git Tree (Directory)
    }

    if (S_ISLNK(st.st_mode))
    {
        return "120000"; // Git Symlink
    }

    if (S_ISREG(st.st_mode))
    {
        // Check if executable by owner (S_IXUSR)
        if (st.st_mode & S_IXUSR)
        {
            return "100755"; // Executable Blob
        }
        else
        {
            return "100644"; // Regular Blob
        }
    }

    // Fallback (unlikely in standard git usage)
    return "100644";
}

std::set<std::string> loadJitIgnore()
{
    std::set<std::string> ignores;
    std::ifstream file(".jitignore");

    if (!file)
        return ignores;

    std::string line;
    while (std::getline(file, line))
    {
        if (line.empty())
            continue;
        ignores.insert(line);
    }

    return ignores;
}

bool addFile(const std::string &filePath)
{
    try
    {
        if (filePath.rfind(".jit", 0) == 0 ||
            filePath.rfind(".git", 0) == 0)
        {
            std::cerr << "fatal: cannot add internal repository files\n";
            return false;
        }

        if (!std::filesystem::exists(filePath))
        {
            std::cerr << "File not found\n";
            return false;
        }

        if (!repositoryExists())
        {
            std::cout << "Error" << std::endl;
            return false;
        }
        auto ignores = loadJitIgnore();
        for (auto &rule : ignores)
        {
            if (filePath.rfind(rule, 0) == 0)
            {
                std::cerr << "ignored: " << filePath << "\n";
                return false;
            }
        }

        std::filesystem::path actualFilePath = filePath;
        std::string hash = computeHashLogic(actualFilePath.string());
        std::string mode = get_git_mode(actualFilePath);
        std::filesystem::path indexPath = ".jit/index";

        std::vector<std::string> entries;
        if (std::filesystem::exists(indexPath))
        {
            std::ifstream indexIn(indexPath);
            if (!indexIn)
                throw std::runtime_error("Cannot open index");

            std::string line;
            while (std::getline(indexIn, line))
            {

                if (!line.empty())
                    entries.push_back(line);
            }
        }

        // 4. Build new entry line
        std::string newEntry = mode + " " + hash + " " + filePath;

        // 5. Replace or append
        bool replaced = false;

        for (std::string &line : entries)
        {
            // format: "100644 <hash> path"
            size_t lastSpace = line.find_last_of(' ');
            std::string existingPath = line.substr(lastSpace + 1);

            if (existingPath == filePath)
            {
                line = newEntry; // replace
                replaced = true;
                break;
            }
        }
        if (!replaced)
            entries.push_back(newEntry);

        // 6. Rewrite full index atomically
        std::ofstream indexOut(indexPath, std::ios::trunc);
        if (!indexOut)
            throw std::runtime_error("Cannot write index");

        for (const std::string &line : entries)
            indexOut << line << "\n";

        return true;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << std::endl;
        return false;
    }
}

// Converts a hex string to a vector of bytes
std::vector<uint8_t> hexToBytes(const std::string &hex)
{
    std::vector<uint8_t> bytes;

    if (hex.length() != 40)
        throw std::runtime_error("Invalid SHA1 length");

    for (size_t i = 0; i < hex.length(); i += 2)
    {
        uint8_t byte = static_cast<uint8_t>(
            std::stoul(hex.substr(i, 2), nullptr, 16));
        bytes.push_back(byte);
    }
    return bytes;
}
struct IndexEntry
{
    std::string mode;
    std::string hash;
    std::string path;
};

struct TreeItem
{
    std::string name;
    std::string mode;
    std::string hash;
};

std::vector<uint8_t> build_tree(const std::vector<uint8_t> &body)
{
    std::string header = "tree " + std::to_string(body.size());

    std::vector<uint8_t> tree;
    tree.insert(tree.end(), header.begin(), header.end());
    tree.push_back(0);
    tree.insert(tree.end(), body.begin(), body.end());

    return tree;
}

// std::string writeSingleTree(const std::vector<IndexEntry> &entries)
// {

//     std::vector<uint8_t> body;

//     for (const IndexEntry &entry : entries)
//     {
//         std::string prefix = entry.mode + " " + entry.path;
//         // mode + space + filename
//         body.insert(body.end(), prefix.begin(), prefix.end());
//         // NULL byte
//         body.push_back(0);
//         // 20 raw bytes of hash
//         std::vector<uint8_t> raw = hexToBytes(entry.hash);
//         body.insert(body.end(), raw.begin(), raw.end());
//     }

//     // build raw tree
//     std::vector<uint8_t> tree = build_tree(body);

//     // hash raw tree
//     std::string hash = sha1(tree);

//     // compress raw tree
//     std::vector<uint8_t> compressed = compress_buffer(tree);

//     // build object path
//     std::filesystem::path folder = ".jit/objects/" + hash.substr(0, 2);
//     std::filesystem::path path = folder / hash.substr(2);

//     std::filesystem::create_directories(folder);

//     // Object already exists → immutable → do nothing
//     if (std::filesystem::exists(path))
//         return hash;

//     // write compressed bytes
//     std::ofstream out(path, std::ios::binary);
//     if (!out)
//         return hash;

//     out.write(reinterpret_cast<char *>(compressed.data()), compressed.size());

//     return hash;
// }

std::string buildTreeForDir(
    const std::string &dir,
    std::map<std::string, std::vector<IndexEntry>> &dirMap,
    std::map<std::string, std::set<std::string>> &children)
{

    if (!dirMap.count(dir) && !children.count(dir))
        return "";

    std::vector<TreeItem> items;

    // 1. Files in this directory
    if (dirMap.count(dir))
    {
        for (const auto &e : dirMap[dir])
            items.push_back({e.path, e.mode, e.hash});
    }

    // 2. Subdirectories
    if (children.count(dir))
    {
        for (const auto &child : children[dir])
        {
            std::string childHash = buildTreeForDir(child, dirMap, children);
            std::string name = std::filesystem::path(child).filename().string();
            items.push_back({name, "040000", childHash});
        }
    }

    // 3. Git global ordering rule
    std::sort(items.begin(), items.end(),
              [](const TreeItem &a, const TreeItem &b)
              {
                  return a.name < b.name;
              });

    // 4. Serialize tree body
    std::vector<uint8_t> body;
    if (items.empty())
        return "";

    for (const auto &item : items)
    {
        std::string prefix = item.mode + " " + item.name;
        body.insert(body.end(), prefix.begin(), prefix.end());
        body.push_back(0);

        auto raw = hexToBytes(item.hash);
        if (raw.size() != 20)
            throw std::runtime_error("Corrupt object hash");

        body.insert(body.end(), raw.begin(), raw.end());
    }

    // 5. Build tree object
    std::vector<uint8_t> tree = build_tree(body);
    std::string hash = sha1(tree);
    std::vector<uint8_t> compressed = compress_buffer(tree);

    std::filesystem::path folder = ".jit/objects/" + hash.substr(0, 2);
    std::filesystem::path path = folder / hash.substr(2);
    std::filesystem::create_directories(folder);

    if (!std::filesystem::exists(path))
    {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<char *>(compressed.data()), compressed.size());
    }

    return hash;
}

bool writeTree()
{
    try
    {
        std::ifstream indexFile(".jit/index");
        if (!indexFile)
            throw std::runtime_error("Cannot open index");

        std::vector<IndexEntry> indexes;
        IndexEntry e;

        while (indexFile >> e.mode >> e.hash >> e.path)
            indexes.push_back(e);

        std::map<std::string, std::vector<IndexEntry>> dirMap;
        std::map<std::string, std::set<std::string>> children;

        // Build directory maps
        for (const auto &e : indexes)
        {
            std::filesystem::path p(e.path);

            std::string parent = p.parent_path().string();
            if (parent == "." || parent == "./")
                parent = "";

            std::string name = p.filename().string();

            IndexEntry ie;
            ie.mode = e.mode;
            ie.hash = e.hash;
            ie.path = name;
            dirMap[parent].push_back(ie);

            std::filesystem::path current = parent;

            while (!current.empty())
            {
                std::filesystem::path pp = current.parent_path();
                std::string parentStr = pp.string();

                if (parentStr == "." || parentStr == "./")
                    parentStr = "";

                children[parentStr].insert(current.string());

                // stop at root
                if (parentStr.empty())
                    break;

                current = pp;
            }
        }

        // Build root tree
        std::string rootHash = buildTreeForDir("", dirMap, children);
        std::cout << rootHash << std::endl;

        return true;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << std::endl;
        return false;
    }
}

std::string getObjectType(const std::string &hash)
{

    try
    {

        // std::cout << "Read Object for hash: " << hash << std::endl;

        std::string file_name = ".jit/objects/" + hash.substr(0, 2) + "/" + hash.substr(2);
        if (!std::filesystem::exists(file_name))
        {
            std::cout << "error" << std::endl;
            return "";
        }
        else
        {
            std::ifstream file(file_name, std::ios::binary);
            if (!file)
                throw std::runtime_error("cannot open object file");

            std::vector<uint8_t> data{
                std::istreambuf_iterator<char>(file),
                std::istreambuf_iterator<char>()};

            std::vector<uint8_t> decompressedData = decompress_buffer(data);

            auto it = std::find(decompressedData.begin(), decompressedData.end(), '\0');

            if (it == decompressedData.end())
                throw std::runtime_error("Corrupt object");

            std::string header(decompressedData.begin(), it);

            size_t space = header.find(' ');
            if (space == std::string::npos)
                throw std::runtime_error("Invalid header");

            return header.substr(0, space);
        }
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return "";
    }
}

bool commitTree(std::string treeHash, std::string message)
{

    try
    {
        std::string file_name = ".jit/objects/" + treeHash.substr(0, 2) + "/" + treeHash.substr(2);
        std::string objectType = getObjectType(treeHash);
        if (!std::filesystem::exists(file_name))
        {
            std::cout << "error" << std::endl;
            return false;
        }
        if (objectType != "tree")
        {
            std::cerr << "error: object is not a tree\n";
            return false;
        }

        std::string parentHash;
        std::ifstream headIn(".jit/refs/heads/master");
        if (headIn.good())
            std::getline(headIn, parentHash);

        std::string content =
            "tree " + treeHash + "\n";

        if (!parentHash.empty())
            content += "parent " + parentHash + "\n";

        time_t now = time(nullptr);
        std::string timestamp = std::to_string(now);

        content +=
            "author You <you@jit> " + timestamp + " +0530\n"
                                                  "committer You <you@jit> " +
            timestamp + " +0530\n\n" +
            message + "\n";

        std::string header = "commit " + std::to_string(content.size());

        std::vector<uint8_t> raw;

        raw.insert(raw.end(), header.begin(), header.end());
        raw.push_back(0);
        raw.insert(raw.end(), content.begin(), content.end());

        std::string commitHash = sha1(raw);
        std::vector<uint8_t> compressed = compress_buffer(raw);
        std::filesystem::path folder = ".jit/objects/" + commitHash.substr(0, 2);
        std::filesystem::path path = folder / commitHash.substr(2);
        std::filesystem::create_directories(folder);

        if (!std::filesystem::exists(path))
        {
            std::ofstream out(path, std::ios::binary);
            out.write(reinterpret_cast<char *>(compressed.data()),
                      compressed.size());
        }

        // update branch
        std::ofstream head(".jit/refs/heads/master", std::ios::trunc);
        head << commitHash << "\n";

        std::cout << commitHash << std::endl;

        return true;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return false;
    }
}

bool getLog()
{
    try
    {
        std::ifstream f(".jit/refs/heads/master");
        std::string hash;
        std::getline(f, hash);

        while (!hash.empty())
        {
            std::string file_name = ".jit/objects/" + hash.substr(0, 2) + "/" + hash.substr(2);
            if (!std::filesystem::exists(file_name))
                break;

            std::ifstream file(file_name, std::ios::binary);
            if (!file)
                throw std::runtime_error("cannot open object file");

            std::vector<uint8_t> data{
                std::istreambuf_iterator<char>(file),
                std::istreambuf_iterator<char>()};

            std::vector<uint8_t> decompressedData = decompress_buffer(data);

            auto it = std::find(decompressedData.begin(), decompressedData.end(), '\0');
            std::string body(it + 1, decompressedData.end());

            size_t sep = body.find("\n\n");
            if (sep == std::string::npos)
                throw std::runtime_error("Invalid commit format");

            std::string headers = body.substr(0, sep);
            std::string message = body.substr(sep + 2);

            std::string tree, parent, authorLine;

            std::istringstream iss(headers);
            std::string line;

            while (std::getline(iss, line))
            {
                if (line.rfind("tree ", 0) == 0)
                    tree = line.substr(5);
                else if (line.rfind("parent ", 0) == 0)
                    parent = line.substr(7);
                else if (line.rfind("author ", 0) == 0)
                    authorLine = line.substr(7);
            }

            // authorLine = "You <you@jit> 1705934321 +0530"

            // Split from the END (important)
            size_t lastSpace = authorLine.find_last_of(' ');
            size_t secondLast = authorLine.find_last_of(' ', lastSpace - 1);

            std::string nameEmail = authorLine.substr(0, secondLast);
            std::string timestampStr = authorLine.substr(
                secondLast + 1,
                lastSpace - secondLast - 1);

            time_t ts = std::stol(timestampStr);
            std::string date = ctime(&ts);
            date.pop_back(); // remove newline
            std::istringstream msgStream(message);
            std::string msgLine;

            std::cout << "commit " << hash << "\n";
            std::cout << "Author: " << nameEmail << "\n";
            std::cout << "Date:   " << date << "\n\n";

            while (std::getline(msgStream, msgLine))
            {
                std::cout << "    " << msgLine << "\n";
            }
            std::cout << "\n";

            hash = parent;
        }
        return true;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return false;
    }
}

std::string readHeadRef()
{
    std::ifstream f(".jit/HEAD");
    std::string line;
    std::getline(f, line);
    // "ref: refs/heads/master"
    return line.substr(5); // refs/heads/master
}
std::string getCurrentBranch()
{
    std::string refPath = readHeadRef();
    return std::filesystem::path(refPath).filename().string();
}

std::string getBranchHash()
{
    std::ifstream f(".jit/refs/heads/master");
    std::string hash;
    std::getline(f, hash);
    return hash;
}

bool gitOnelineLog()
{

    try
    {
        std::ifstream f(".jit/refs/heads/master");
        std::string hash;
        std::getline(f, hash);

        while (!hash.empty())
        {
            std::string file_name = ".jit/objects/" + hash.substr(0, 2) + "/" + hash.substr(2);
            if (!std::filesystem::exists(file_name))
                break;

            std::ifstream file(file_name, std::ios::binary);
            if (!file)
                throw std::runtime_error("cannot open object file");

            std::vector<uint8_t> data{
                std::istreambuf_iterator<char>(file),
                std::istreambuf_iterator<char>()};

            std::vector<uint8_t> decompressedData = decompress_buffer(data);

            auto it = std::find(decompressedData.begin(), decompressedData.end(), '\0');

            std::string body(it + 1, decompressedData.end());
            size_t sep = body.find("\n\n");
            if (sep == std::string::npos)
                throw std::runtime_error("Invalid commit format");

            std::string headers = body.substr(0, sep);
            std::string message = body.substr(sep + 2);
            std::string tree, parent, author;

            std::istringstream iss(headers);
            std::string line;

            while (std::getline(iss, line))
            {
                if (line.rfind("tree ", 0) == 0)
                    tree = line.substr(5);
                else if (line.rfind("parent ", 0) == 0)
                    parent = line.substr(7);
                else if (line.rfind("author ", 0) == 0)
                    author = line.substr(7);
            }

            std::string firstLine = message.substr(0, message.find('\n'));

            std::string branch = getCurrentBranch();
            std::string branchHash = getBranchHash();

            std::cout << hash.substr(0, 7) << " ";

            if (hash == branchHash)
            {
                std::cout << " (HEAD -> " << branch << ") ";
            }
            std::cout << firstLine << "\n";

            hash = parent;
        }
        return true;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return false;
    }
}

struct TreeEntry
{
    std::string mode;
    std::string name;
    std::string hash;
};

std::vector<TreeEntry> parse_tree(const std::string &tree_hash)
{
    std::string path = ".jit/objects/" + tree_hash.substr(0, 2) + "/" + tree_hash.substr(2);
    std::ifstream file(path, std::ios::binary);
    if (!file)
        throw std::runtime_error("cannot open tree");

    std::vector<uint8_t> data{
        std::istreambuf_iterator<char>(file),
        std::istreambuf_iterator<char>()};

    std::vector<uint8_t> decompressed = decompress_buffer(data);
    auto it = std::find(decompressed.begin(), decompressed.end(), '\0');

    std::vector<uint8_t> body(it + 1, decompressed.end());

    std::vector<TreeEntry> entries;
    size_t i = 0;

    while (i < body.size())
    {
        size_t spacePos = i;
        while (body[spacePos] != ' ')
            spacePos++;

        std::string mode(body.begin() + i, body.begin() + spacePos);

        size_t nameStart = spacePos + 1;
        size_t nullPos = nameStart;
        while (body[nullPos] != '\0')
            nullPos++;

        std::string name(body.begin() + nameStart, body.begin() + nullPos);

        size_t hashStart = nullPos + 1;
        std::vector<uint8_t> hashBytes(
            body.begin() + hashStart,
            body.begin() + hashStart + 20);

        std::ostringstream oss;
        for (uint8_t b : hashBytes)
            oss << std::hex << std::setw(2) << std::setfill('0') << (int)b;

        std::string hashHex = oss.str();

        entries.push_back({mode, name, hashHex});
        i = hashStart + 20;
    }

    return entries;
}

void materialize_blob(const std::string &hash,
                      const std::filesystem::path &path)
{
    std::string objPath = ".jit/objects/" + hash.substr(0, 2) + "/" + hash.substr(2);
    std::ifstream file(objPath, std::ios::binary);
    if (!file)
        throw std::runtime_error("cannot open blob");

    std::vector<uint8_t> data{
        std::istreambuf_iterator<char>(file),
        std::istreambuf_iterator<char>()};

    std::vector<uint8_t> decompressed = decompress_buffer(data);
    auto it = std::find(decompressed.begin(), decompressed.end(), '\0');

    std::vector<uint8_t> content(it + 1, decompressed.end());

    std::ofstream out(path, std::ios::binary);
    out.write((char *)content.data(), content.size());
}

void materialize_tree(const std::string &tree_hash,
                      const std::filesystem::path &target_path)
{
    auto entries = parse_tree(tree_hash);

    for (const auto &e : entries)
    {
        std::filesystem::path fullPath = target_path / e.name;

        if (e.mode == "040000")
        {
            std::filesystem::create_directory(fullPath);
            materialize_tree(e.hash, fullPath);
        }
        else
        {
            materialize_blob(e.hash, fullPath);
        }
    }
}

std::string get_tree_from_commit(std::string commit_hash)
{
    try
    {
        std::string file_name = ".jit/objects/" + commit_hash.substr(0, 2) + "/" + commit_hash.substr(2);
        if (!std::filesystem::exists(file_name))
        {
            std::cout << "error" << std::endl;
            return "";
        }
        else
        {
            std::ifstream file(file_name, std::ios::binary);
            if (!file)
                throw std::runtime_error("cannot open object file");

            std::vector<uint8_t> data{
                std::istreambuf_iterator<char>(file),
                std::istreambuf_iterator<char>()};

            std::vector<uint8_t> decompressedData = decompress_buffer(data);

            auto it = std::find(decompressedData.begin(), decompressedData.end(), '\0');

            std::vector<uint8_t> treeHash;

            if (it != decompressedData.end())
            {
                // Start from 'it + 1' to skip the null byte itself
                for (auto i = it + 1; i != decompressedData.end(); ++i)
                {
                    treeHash.push_back(*i);
                    if (*i == '\n')
                    {
                        break;
                    }
                }
            }
            std::string line(treeHash.begin(), treeHash.end());
            size_t spacePos = line.find(' ');
            if (spacePos == std::string::npos)
                throw std::runtime_error("Invalid commit format");

            std::string tree_hash = line.substr(spacePos + 1);

            if (!tree_hash.empty() && tree_hash.back() == '\n')
                tree_hash.pop_back();
            std::cout << tree_hash << std::endl;
            return tree_hash;
        }
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return "";
    }
}

void clear_working_directory()
{
    for (const auto &entry : std::filesystem::directory_iterator("."))
    {
        if (entry.path().filename() == ".jit")
            continue;

        std::filesystem::remove_all(entry.path());
    }
}

bool checkout_jit(std::string commit_hash)
{
    try
    {
        clear_working_directory();
        std::string tree_hash = get_tree_from_commit(commit_hash);
        materialize_tree(tree_hash, ".");
        return true;
    }
    catch (...)
    {
        return false;
    }
}

std::string returnCommitHash()
{

    std::ifstream headFile(".jit/HEAD");
    if (!headFile.is_open())
        throw std::runtime_error("Cannot open .jit/HEAD");

    std::string token, refPath;
    headFile >> token >> refPath;

    // Example: "refs/heads/main"

    std::ifstream refFile(".jit/" + refPath);
    if (!refFile.is_open())
        throw std::runtime_error("Cannot open ref file");

    std::string commitHash;
    refFile >> commitHash;

    return commitHash;
}

std::string readObject(std::string hash)
{
    // 1. Construct the path (e.g., .jit/objects/ab/1234...)
    std::filesystem::path objPath = ".jit/objects/" + hash.substr(0, 2) + "/" + hash.substr(2);

    // 2. Check if file exists
    if (!std::filesystem::exists(objPath))
    {
        std::cerr << "Error: Object " << hash << " not found." << std::endl;
        return "";
    }

    // 3. Open the file in binary mode
    std::ifstream file(objPath, std::ios::binary);
    if (!file)
    {
        throw std::runtime_error("Cannot open object file: " + objPath.string());
    }

    // 4. Read the file into a buffer
    std::vector<uint8_t> compressedData(
        (std::istreambuf_iterator<char>(file)),
        std::istreambuf_iterator<char>());

    // 5. Decompress the data
    std::vector<uint8_t> decompressedData = decompress_buffer(compressedData);

    // 6. Find the null separator between header and content
    // Format: "blob <size>\0<content>"
    auto nullTerminator = std::find(decompressedData.begin(), decompressedData.end(), '\0');

    if (nullTerminator != decompressedData.end())
    {
        // 7. Extract content (everything after the null byte)
        // Convert the range [nullTerminator + 1, end] to a std::string
        std::string content(nullTerminator + 1, decompressedData.end());

        // Print content to stdout (mimicking 'git cat-file -p')
        // std::cout << content << std::endl;

        return content;
    }
    else
    {
        std::cerr << "Error: Invalid object format (no header separator found)." << std::endl;
        return "";
    }
}

std::string extractTreeHash(const std::string &commitData)
{
    std::istringstream iss(commitData);
    std::string line;

    while (std::getline(iss, line))
    {
        if (line.rfind("tree ", 0) == 0)
        {
            return line.substr(5); // everything after "tree "
        }
    }

    throw std::runtime_error("No tree hash found in commit");
}

std::string hashFileInMemory(const std::string &filename)
{
    std::ifstream file(filename, std::ios::binary);
    if (!file)
        throw std::runtime_error("Cannot open file");

    std::vector<uint8_t> data{
        std::istreambuf_iterator<char>(file),
        std::istreambuf_iterator<char>()};

    auto blob = build_blob(data);
    return sha1(blob);
}
std::map<std::string, std::string> buildWorkingTree()
{
    std::map<std::string, std::string> wt;
    auto ignores = loadJitIgnore();

    for (auto &p : std::filesystem::recursive_directory_iterator("."))
    {
        if (!p.is_regular_file())
            continue;

        auto rel = std::filesystem::relative(p.path(), ".");
        std::string relPath = rel.string();

        if (relPath.rfind(".jit", 0) == 0 ||
            relPath.rfind(".git", 0) == 0)
            continue;

        // apply .jitignore
        bool ignored = false;
        for (auto &rule : ignores)
        {
            if (relPath.rfind(rule, 0) == 0)
            {
                ignored = true;
                break;
            }
        }
        if (ignored)
            continue;

        std::string hash = hashFileInMemory(relPath);
        wt[relPath] = hash;
    }

    return wt;
}

bool status()
{
    try
    {
        std::string commitHash = returnCommitHash();
        std::string treeHash = get_tree_from_commit(commitHash);

        auto entries = parse_tree(treeHash);
        std::map<std::string, std::string> head;

        for (auto &e : entries)
            head[e.name] = e.hash;

        auto working = buildWorkingTree();

        for (auto &[path, h] : head)
        {
            if (!working.count(path))
                std::cout << "deleted: " << path << "\n";
            else if (working[path] != h)
                std::cout << "modified: " << path << "\n";
        }

        for (auto &[path, h] : working)
        {
            if (!head.count(path))
                std::cout << "untracked: " << path << "\n";
        }

        return true;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return false;
    }
}

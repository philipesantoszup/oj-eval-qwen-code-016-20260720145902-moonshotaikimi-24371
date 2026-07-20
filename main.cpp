#include <iostream>
#include <fstream>
#include <cstring>
#include <vector>
#include <algorithm>
#include <string>

using namespace std;

// B+ Tree node structure for file storage
// Each node is stored in a file block
// Key: string (max 64 chars), Value: int

const int MAX_KEYS = 100;      // Max keys per node (tuned for performance)
const int MAX_VALUES = 100;    // Max values per key entry
const char* INDEX_FILE = "bpt_index.dat";
const char* DATA_FILE = "bpt_data.dat";

// Node types
const int NODE_TYPE_LEAF = 1;
const int NODE_TYPE_INTERNAL = 2;

// Node header structure (stored in file)
struct NodeHeader {
    int type;           // 1 = leaf, 2 = internal
    int key_count;      // Number of keys in this node
    int parent;         // Parent node offset (-1 if root)
    int next_sibling;   // Next sibling offset (for leaf nodes, -1 if none)
    int is_root;        // 1 if root node
};

// Key entry for internal node (stores key + child pointer)
struct KeyEntry {
    char key[64];       // null-terminated string
    int child_offset;   // Offset of child node in file
};

// Data entry for leaf node (key + values)
struct DataEntry {
    char key[64];       // null-terminated string
    int value_count;    // Number of values
    int values[MAX_VALUES]; // Array of values (sorted)
};

// Node structure for in-memory manipulation
struct BPTNode {
    NodeHeader header;
    vector<pair<string, int>> internal_keys;  // For internal nodes: key -> child offset
    vector<pair<string, vector<int>>> leaf_entries;  // For leaf nodes: key -> values
};

class BPlusTree {
private:
    fstream idx_file;
    int root_offset;
    bool file_opened;

    // Open index file
    void openFile() {
        if (file_opened) return;
        
        // Check if file exists
        ifstream test(INDEX_FILE, ios::binary);
        bool exists = test.good();
        test.close();
        
        if (exists) {
            idx_file.open(INDEX_FILE, ios::binary | ios::in | ios::out);
            // Read root offset from beginning
            idx_file.seekg(0);
            idx_file.read(reinterpret_cast<char*>(&root_offset), sizeof(int));
        } else {
            // Create new file
            idx_file.open(INDEX_FILE, ios::binary | ios::in | ios::out | ios::trunc);
            // Initialize with root offset = -1 (no root yet)
            root_offset = -1;
            idx_file.write(reinterpret_cast<char*>(&root_offset), sizeof(int));
            idx_file.flush();
        }
        file_opened = true;
    }

    // Write root offset to file
    void writeRootOffset() {
        if (!file_opened) openFile();
        idx_file.seekp(0);
        idx_file.write(reinterpret_cast<char*>(&root_offset), sizeof(int));
        idx_file.flush();
    }

    // Allocate a new node in file, return its offset
    int allocateNode(int type) {
        if (!file_opened) openFile();
        
        // Go to end of file
        idx_file.seekp(0, ios::end);
        int offset = idx_file.tellp();
        
        // Write empty node header
        NodeHeader header;
        header.type = type;
        header.key_count = 0;
        header.parent = -1;
        header.next_sibling = -1;
        header.is_root = (offset == sizeof(int)) ? 1 : 0;  // First node is root
        
        idx_file.write(reinterpret_cast<char*>(&header), sizeof(NodeHeader));
        
        // Write empty key slots
        if (type == NODE_TYPE_INTERNAL) {
            KeyEntry empty;
            memset(&empty, 0, sizeof(KeyEntry));
            empty.child_offset = -1;
            for (int i = 0; i < MAX_KEYS; i++) {
                idx_file.write(reinterpret_cast<char*>(&empty), sizeof(KeyEntry));
            }
        } else {
            DataEntry empty;
            memset(&empty, 0, sizeof(DataEntry));
            for (int i = 0; i < MAX_KEYS; i++) {
                idx_file.write(reinterpret_cast<char*>(&empty), sizeof(DataEntry));
            }
        }
        
        idx_file.flush();
        return offset;
    }

    // Read node from file
    BPTNode readNode(int offset) {
        BPTNode node;
        if (!file_opened) openFile();
        
        idx_file.seekg(offset);
        idx_file.read(reinterpret_cast<char*>(&node.header), sizeof(NodeHeader));
        
        if (node.header.type == NODE_TYPE_INTERNAL) {
            for (int i = 0; i < node.header.key_count; i++) {
                KeyEntry entry;
                idx_file.read(reinterpret_cast<char*>(&entry), sizeof(KeyEntry));
                node.internal_keys.push_back({string(entry.key), entry.child_offset});
            }
        } else {
            for (int i = 0; i < node.header.key_count; i++) {
                DataEntry entry;
                idx_file.read(reinterpret_cast<char*>(&entry), sizeof(DataEntry));
                vector<int> vals;
                for (int j = 0; j < entry.value_count; j++) {
                    vals.push_back(entry.values[j]);
                }
                node.leaf_entries.push_back({string(entry.key), vals});
            }
        }
        
        return node;
    }

    // Write node to file
    void writeNode(int offset, const BPTNode& node) {
        if (!file_opened) openFile();
        
        idx_file.seekp(offset);
        
        // Write header
        NodeHeader header = node.header;
        header.key_count = (node.header.type == NODE_TYPE_INTERNAL) ? 
                           node.internal_keys.size() : node.leaf_entries.size();
        idx_file.write(reinterpret_cast<char*>(&header), sizeof(NodeHeader));
        
        // Write data
        if (node.header.type == NODE_TYPE_INTERNAL) {
            for (const auto& kv : node.internal_keys) {
                KeyEntry entry;
                memset(&entry, 0, sizeof(KeyEntry));
                strncpy(entry.key, kv.first.c_str(), 63);
                entry.key[63] = '\0';
                entry.child_offset = kv.second;
                idx_file.write(reinterpret_cast<char*>(&entry), sizeof(KeyEntry));
            }
            // Fill remaining slots with empty
            KeyEntry empty;
            memset(&empty, 0, sizeof(KeyEntry));
            empty.child_offset = -1;
            int remaining = MAX_KEYS - node.internal_keys.size();
            for (int i = 0; i < remaining; i++) {
                idx_file.write(reinterpret_cast<char*>(&empty), sizeof(KeyEntry));
            }
        } else {
            for (const auto& kv : node.leaf_entries) {
                DataEntry entry;
                memset(&entry, 0, sizeof(DataEntry));
                strncpy(entry.key, kv.first.c_str(), 63);
                entry.key[63] = '\0';
                entry.value_count = kv.second.size();
                for (size_t j = 0; j < kv.second.size() && j < MAX_VALUES; j++) {
                    entry.values[j] = kv.second[j];
                }
                idx_file.write(reinterpret_cast<char*>(&entry), sizeof(DataEntry));
            }
            // Fill remaining slots with empty
            DataEntry empty;
            memset(&empty, 0, sizeof(DataEntry));
            int remaining = MAX_KEYS - node.leaf_entries.size();
            for (int i = 0; i < remaining; i++) {
                idx_file.write(reinterpret_cast<char*>(&empty), sizeof(DataEntry));
            }
        }
        
        idx_file.flush();
    }

    // Split leaf node
    void splitLeaf(int leaf_offset, BPTNode& leaf) {
        // Create new leaf node
        int new_leaf_offset = allocateNode(NODE_TYPE_LEAF);
        BPTNode new_leaf;
        new_leaf.header.type = NODE_TYPE_LEAF;
        new_leaf.header.parent = leaf.header.parent;
        new_leaf.header.next_sibling = leaf.header.next_sibling;
        new_leaf.header.is_root = 0;
        
        // Move half the entries to new leaf
        int mid = leaf.leaf_entries.size() / 2;
        for (size_t i = mid; i < leaf.leaf_entries.size(); i++) {
            new_leaf.leaf_entries.push_back(leaf.leaf_entries[i]);
        }
        leaf.leaf_entries.resize(mid);
        
        // Update sibling pointer
        leaf.header.next_sibling = new_leaf_offset;
        
        // Get the first key of new leaf (promotion key)
        string promote_key = new_leaf.leaf_entries[0].first;
        
        // Write nodes
        writeNode(leaf_offset, leaf);
        writeNode(new_leaf_offset, new_leaf);
        
        // Update parent
        if (leaf.header.parent == -1) {
            // Create new root
            int new_root_offset = allocateNode(NODE_TYPE_INTERNAL);
            BPTNode new_root;
            new_root.header.type = NODE_TYPE_INTERNAL;
            new_root.header.parent = -1;
            new_root.header.is_root = 1;
            new_root.internal_keys.push_back({promote_key, new_leaf_offset});
            // Need to handle the left child properly
            // The structure should be: [leaf] < [promote_key] < [new_leaf]
            // This is a simplified version - full B+ tree needs more careful handling
            writeNode(new_root_offset, new_root);
            root_offset = new_root_offset;
            writeRootOffset();
            
            // Update leaf parent
            leaf.header.parent = new_root_offset;
            new_leaf.header.parent = new_root_offset;
            writeNode(leaf_offset, leaf);
            writeNode(new_leaf_offset, new_leaf);
        } else {
            // Insert into parent
            BPTNode parent = readNode(leaf.header.parent);
            // Find position to insert
            size_t pos = 0;
            for (; pos < parent.internal_keys.size(); pos++) {
                if (parent.internal_keys[pos].first > promote_key) break;
            }
            parent.internal_keys.insert(parent.internal_keys.begin() + pos, {promote_key, new_leaf_offset});
            writeNode(leaf.header.parent, parent);
            
            // Check if parent needs splitting
            if (parent.internal_keys.size() > MAX_KEYS) {
                // TODO: Implement internal node split
            }
        }
    }

public:
    BPlusTree() : root_offset(-1), file_opened(false) {}
    
    ~BPlusTree() {
        if (file_opened) {
            idx_file.close();
        }
    }

    // Insert a key-value pair
    void insert(const string& key, int value) {
        openFile();
        
        if (root_offset == -1) {
            // Create root as leaf
            root_offset = allocateNode(NODE_TYPE_LEAF);
            writeRootOffset();
            
            BPTNode root;
            root.header.type = NODE_TYPE_LEAF;
            root.header.parent = -1;
            root.header.is_root = 1;
            root.leaf_entries.push_back({key, {value}});
            writeNode(root_offset, root);
            return;
        }
        
        // Find leaf node for insertion
        int cur_offset = root_offset;
        BPTNode cur = readNode(cur_offset);
        
        // Traverse to leaf
        while (cur.header.type == NODE_TYPE_INTERNAL) {
            // Find appropriate child
            int child_offset = -1;
            for (size_t i = 0; i < cur.internal_keys.size(); i++) {
                if (key < cur.internal_keys[i].first) {
                    // Use left child of this key
                    // For simplicity, assume structure: child0, key0, child1, key1, ...
                    // This needs proper implementation
                    child_offset = cur.internal_keys[i].second;
                    break;
                }
            }
            if (child_offset == -1 && !cur.internal_keys.empty()) {
                child_offset = cur.internal_keys.back().second;
            }
            if (child_offset == -1) {
                // Should not happen in proper B+ tree
                return;
            }
            cur_offset = child_offset;
            cur = readNode(cur_offset);
        }
        
        // Now at leaf node
        // Check if key exists
        bool found = false;
        for (auto& entry : cur.leaf_entries) {
            if (entry.first == key) {
                // Check if value already exists
                auto it = lower_bound(entry.second.begin(), entry.second.end(), value);
                if (it != entry.second.end() && *it == value) {
                    return; // Duplicate, don't insert
                }
                entry.second.insert(it, value);
                found = true;
                break;
            }
        }
        
        if (!found) {
            // Insert new entry in sorted position
            size_t pos = 0;
            for (; pos < cur.leaf_entries.size(); pos++) {
                if (cur.leaf_entries[pos].first > key) break;
            }
            cur.leaf_entries.insert(cur.leaf_entries.begin() + pos, {key, {value}});
        }
        
        writeNode(cur_offset, cur);
        
        // Check for split
        if (cur.leaf_entries.size() > MAX_KEYS) {
            splitLeaf(cur_offset, cur);
        }
    }

    // Delete a key-value pair
    void remove(const string& key, int value) {
        openFile();
        if (root_offset == -1) return;
        
        // Find leaf node
        int cur_offset = root_offset;
        BPTNode cur = readNode(cur_offset);
        
        while (cur.header.type == NODE_TYPE_INTERNAL) {
            int child_offset = -1;
            for (size_t i = 0; i < cur.internal_keys.size(); i++) {
                if (key < cur.internal_keys[i].first) {
                    child_offset = cur.internal_keys[i].second;
                    break;
                }
            }
            if (child_offset == -1 && !cur.internal_keys.empty()) {
                child_offset = cur.internal_keys.back().second;
            }
            if (child_offset == -1) return;
            cur_offset = child_offset;
            cur = readNode(cur_offset);
        }
        
        // Now at leaf - find and remove value
        for (auto& entry : cur.leaf_entries) {
            if (entry.first == key) {
                auto it = lower_bound(entry.second.begin(), entry.second.end(), value);
                if (it != entry.second.end() && *it == value) {
                    entry.second.erase(it);
                    // If no more values, remove the entry entirely
                    if (entry.second.empty()) {
                        auto entry_it = cur.leaf_entries.begin();
                        for (; entry_it != cur.leaf_entries.end(); ++entry_it) {
                            if (entry_it->first == key) {
                                cur.leaf_entries.erase(entry_it);
                                break;
                            }
                        }
                    }
                    writeNode(cur_offset, cur);
                }
                return;
            }
        }
    }

    // Find all values for a key
    vector<int> find(const string& key) {
        openFile();
        if (root_offset == -1) return {};
        
        // Find leaf node
        int cur_offset = root_offset;
        BPTNode cur = readNode(cur_offset);
        
        while (cur.header.type == NODE_TYPE_INTERNAL) {
            int child_offset = -1;
            for (size_t i = 0; i < cur.internal_keys.size(); i++) {
                if (key < cur.internal_keys[i].first) {
                    child_offset = cur.internal_keys[i].second;
                    break;
                }
            }
            if (child_offset == -1 && !cur.internal_keys.empty()) {
                child_offset = cur.internal_keys.back().second;
            }
            if (child_offset == -1) return {};
            cur_offset = child_offset;
            cur = readNode(cur_offset);
        }
        
        // Search in leaf
        for (const auto& entry : cur.leaf_entries) {
            if (entry.first == key) {
                return entry.second;
            }
        }
        
        return {};
    }
};

int main() {
    ios::sync_with_stdio(false);
    cin.tie(nullptr);
    
    int n;
    cin >> n;
    cin.ignore();
    
    BPlusTree tree;
    
    for (int i = 0; i < n; i++) {
        string line;
        getline(cin, line);
        
        // Parse command
        size_t pos1 = line.find(' ');
        string cmd = line.substr(0, pos1);
        
        if (cmd == "insert") {
            size_t pos2 = line.find(' ', pos1 + 1);
            string index = line.substr(pos1 + 1, pos2 - pos1 - 1);
            int value = stoi(line.substr(pos2 + 1));
            tree.insert(index, value);
        } else if (cmd == "delete") {
            size_t pos2 = line.find(' ', pos1 + 1);
            string index = line.substr(pos1 + 1, pos2 - pos1 - 1);
            int value = stoi(line.substr(pos2 + 1));
            tree.remove(index, value);
        } else if (cmd == "find") {
            string index = line.substr(pos1 + 1);
            vector<int> values = tree.find(index);
            if (values.empty()) {
                cout << "null\n";
            } else {
                for (size_t j = 0; j < values.size(); j++) {
                    if (j > 0) cout << " ";
                    cout << values[j];
                }
                cout << "\n";
            }
        }
    }
    
    return 0;
}

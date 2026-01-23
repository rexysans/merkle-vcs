# JIT — A Minimal Git Internals Implementation in C++

## Overview

**JIT** is a minimal educational reimplementation of core Git internals, written in C++.
The goal of this project is not to clone Git’s full feature set, but to understand how Git actually works under the hood.

This project explores:

- Content-addressed storage
- Immutable objects
- Merkle tree–based state representation
- Commit graphs
- Working directory materialization
- Basic version control operations

JIT is intended as a learning project for systems design and version control concepts.

---

## Implemented Concepts

### Object Model

JIT implements the same core object types as Git:

- **Blob** — file contents
- **Tree** — directory structure
- **Commit** — snapshot with metadata

Objects are stored using:

- SHA-1 hashing
- zlib compression
- `.jit/objects/xx/yyyy...` layout

All objects are immutable and content-addressed.

---

### Merkle Tree (Hash DAG)

Repository state is represented as a Merkle tree:

- Each tree hash depends on its children.
- Each commit hash depends on the root tree.
- Identical subtrees are automatically deduplicated.

This forms a hash-directed acyclic graph (DAG), not just a simple tree.

---

## Core Features

### Repository Initialization

```sh
jit init
```

Creates:

```
.jit/
  objects/
  refs/heads/
  HEAD
```

---

### Hashing and Storage

```sh
jit add <file>
```

- Hashes file as a blob
- Compresses and stores object
- Adds entry to `.jit/index`

---

### Tree Construction

```sh
jit write-tree
```

- Builds directory trees from index
- Produces a root tree object

---

### Commit Creation

```sh
jit commit -m "message"
```

- Creates commit object
- Links to parent commit
- Updates branch reference

---

### Log

```sh
jit log
jit log --oneline
```

- Traverses commit graph via parent links

---

### Status

```sh
jit status
```

Compares:

- HEAD tree
- Working directory
- `.jitignore` rules

Reports:

- modified
- deleted
- untracked files

---

### Checkout

```sh
jit checkout <commit-hash>
```

- Clears working directory
- Materializes tree from commit
- Restores files from blobs

---

### .jitignore

JIT supports a simple `.jitignore` file, e.g.:

```
build/
*.out
node_modules/
```

Ignored paths are skipped during add and status.

---

## What This Project Is

- A study of Git’s internal data model
- An exercise in systems-level programming
- A demonstration of content-addressed storage
- A practical implementation of Merkle DAGs

---

## What This Project Is Not

This project is **NOT**:

- A full Git replacement
- A production-ready VCS
- A feature-complete implementation
- A CLI-compatible clone of Git

Many features are intentionally omitted:

- branching
- merging
- rebasing
- networking
- packfiles
- diff algorithms

---

## Key Takeaways

Through this project, the following core concepts were explored:

- Hash-based identity
- Immutability
- Snapshot-based versioning
- Structural sharing
- Directed acyclic graphs
- Separation of working tree, index, and repository

---

## Why This Exists

The purpose of this project is understanding, not utility.

Most developers use Git daily without ever seeing:

- what a commit actually is
- why trees exist
- how hashes define history
- why Git is effectively a graph database

This project makes those ideas concrete.

---

## Final Note

This repository represents a learning milestone in systems design.
It is intentionally left as a snapshot of exploration, not a polished product.

The real value of this project is not the code itself —
it is the mental model of how modern version control systems work.

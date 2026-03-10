#!/usr/bin/env python3
import os
import sys

def fix_links(root_dir):
    for root, dirs, files in os.walk(root_dir):
        for name in files + dirs:
            path = os.path.join(root, name)
            if os.path.islink(path):
                target = os.readlink(path)
                if target.startswith('/'):
                    # It's an absolute link, make it relative to the sysroot
                    new_target = os.path.join(root_dir, target.lstrip('/'))
                    if os.path.exists(new_target):
                        # Convert to relative path
                        rel_target = os.path.relpath(new_target, root)
                        print(f"Fixing {path}: {target} -> {rel_target}")
                        os.unlink(path)
                        os.symlink(rel_target, path)
                    else:
                        print(f"Warning: target {target} (resolved to {new_target}) does not exist for {path}")

if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(f"Usage: {sys.argv[0]} <sysroot_path>")
        sys.exit(1)
    
    sysroot = os.path.abspath(sys.argv[1])
    if not os.path.isdir(sysroot):
        print(f"Error: {sysroot} is not a directory")
        sys.exit(1)
        
    fix_links(sysroot)

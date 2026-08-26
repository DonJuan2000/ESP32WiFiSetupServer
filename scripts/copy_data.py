import os
import shutil
import sys

Import("env")

if "env" in locals() or "env" in globals():
    # Determine the root path of the library
    current_dir = os.getcwd()
    lib_dir = current_dir
    # Walk upwards until we find 'library.json'
    while not os.path.isfile(os.path.join(lib_dir, "library.json")):
        parent = os.path.dirname(lib_dir)
        if parent == lib_dir: 
            lib_dir = os.path.dirname(current_dir)
            break
        lib_dir = parent
        
    lib_data_dir = os.path.join(lib_dir, "data")
    project_dir = env.subst("$PROJECT_DIR")
    project_data_dir = os.path.join(project_dir, "data")

    def copy_recursive(src, dst):
        if os.path.isdir(src):
            if not os.path.exists(dst):
                os.makedirs(dst)
            for item in os.listdir(src):
                copy_recursive(os.path.join(src, item), os.path.join(dst, item))
        else:
            shutil.copy2(src, dst)

    def sync_data_files():
        print("\n==================================================")
        print("[+] ESP32WifiWebManager: Syncing LittleFS data files...")
        
        if not os.path.exists(lib_data_dir):
            print(f"[-] ERROR: Library 'data' directory does not exist at: {lib_data_dir}")
            print("==================================================\n")
            sys.stdout.flush()
            return

        # Ensure project data/ folder exists
        if not os.path.exists(project_data_dir):
            os.makedirs(project_data_dir)
            print(f"[+] Created project data folder: {project_data_dir}")

        # Copy files/folders over
        for item in os.listdir(lib_data_dir):
            src_path = os.path.join(lib_data_dir, item)
            dst_path = os.path.join(project_data_dir, item)
            
            copy_recursive(src_path, dst_path)
            print(f"    -> Synced: {item}")

        print("[+] LittleFS sync complete!")
        print("==================================================\n")
        sys.stdout.flush()
        
    sync_data_files()
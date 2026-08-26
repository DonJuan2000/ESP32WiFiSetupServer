// postbuild.js
import { glob } from 'glob';
import fs from 'fs-extra';
import path from 'path';
import { fileURLToPath } from 'url';
import zlib from 'zlib';
import { pipeline } from 'stream/promises';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);

// --- Configuration ---
const buildDir = path.join(__dirname, 'build');
const extensionsToCompress = ['.js', '.css', '.html', '.svg', '.json', '.png', '.ico'];
const staticDir = path.join(__filename, '..', '..', 'data', 'wifi_server');

console.log(`Target static directory: ${staticDir}`);

async function compressFile(filePath) {
    const readStream = fs.createReadStream(filePath);
    const writeStream = fs.createWriteStream(`${filePath}.gz`);
    const gzip = zlib.createGzip({ level: 9 }); // Best compression

    await pipeline(readStream, gzip, writeStream);
}

async function main() {
    console.log('--- Starting post-build script for LittleFS ---');
    // Check if the build directory exists
    if (!fs.existsSync(buildDir)) {
        console.error(`Error: Source directory ${buildDir} not found. Build may have failed. Aborting.`);
        return;
    }
    console.log('Build directory found. Proceeding...');

    // Find all files to be compressed
    const compressSearchPattern = path.join(buildDir, `**/*.{${extensionsToCompress.map(ext => ext.substring(1)).join(',')}}`).replace(/\\/g, '/');
    console.log(`\nStep 1: Compressing and removing original files...`);
    const filesToCompress = await glob(compressSearchPattern);

    if (filesToCompress.length === 0) {
        console.warn('Warning: No files found to compress.');
    } else {
        // Process all compressions in parallel for speed
        const compressionPromises = filesToCompress.map(async (file) => {
            try {
                await compressFile(file);
                await fs.unlink(file); // Delete original file after successful compression
            } catch (err) {
                console.error(`\nFailed to process file ${file}:`, err);
            }
        });

        await Promise.all(compressionPromises);
        console.log(`\nCompressed and deleted ${filesToCompress.length} original files.`);
    }

    // Copy all processed files to the static directory
    if (!staticDir) {
        console.warn('\nWarning: `staticDir` is not defined. Skipping final copy step.');
    } else {
        console.log(`\nStep 2: Copying processed files to ${staticDir} (Preserving structure)`);
        try {
            // Empty the target directory first to ensure no stale files from previous builds remain
            await fs.emptyDir(staticDir); 
            // Copy everything recursively, preserving folders like _app/immutable/...
            await fs.copy(buildDir, staticDir, { overwrite: true });
            console.log(`Successfully copied files to the static directory.`);
        } catch (err) {
            console.error(`\nError copying files to static directory:`, err);
        }
    }

    // Clean up the original build directory
    console.log(`\nStep 3: Cleaning up original build directory: ${buildDir}`);
    await fs.remove(buildDir);
    console.log('\n--- Post-build script finished successfully! ---');
}

// Run the main function and catch any errors
main().catch(err => {
    console.error('\nAn unexpected error occurred:', err);
    process.exit(1);
});
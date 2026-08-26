import tailwindcss from '@tailwindcss/vite';
import { sveltekit } from '@sveltejs/kit/vite';
import { defineConfig } from 'vite';

export default defineConfig({
	plugins: [tailwindcss(), sveltekit()],
	build: {
		minify: true,
		rollupOptions: {
			output: {
				// Keep a tiny 4-character hash so internal SvelteKit glue-code 
				// chunks don't accidentally overwrite each other during the build.
				entryFileNames: 'assets/[name]-[hash:4].js',
				chunkFileNames: 'assets/[name]-[hash:4].js',
				assetFileNames: 'assets/[name]-[hash:4].[ext]'
			}
		}
	}
});
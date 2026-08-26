import adapter from '@sveltejs/adapter-static';

/** @type {import('@sveltejs/kit').Config} */
const config = {
	kit: {
		adapter: adapter({
			// default options are shown. On some platforms
			// these options are set automatically.
			pages: 'build',
			assets: 'build',
			fallback: null,
			precompress: false
		}),
		// Ensure all routes are treated as prerenderable
		prerender: {
			entries: ['*']
		},
		paths: {
			relative: false
		}
	}
};

export default config;
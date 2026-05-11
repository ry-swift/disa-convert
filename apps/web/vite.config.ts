import vue from '@vitejs/plugin-vue';
import { defineConfig } from 'vite';
import { fileURLToPath } from 'node:url';

const DEFERRED_INITIAL_PRELOAD_CHUNKS = [
  'pixi',
  'newstroke-glyphs',
  'interop-vendors'
] as const;

function isDeferredInitialPreload(dependency: string): boolean {
  const fileName = dependency.split('/').pop() ?? dependency;
  return DEFERRED_INITIAL_PRELOAD_CHUNKS.some((chunkName) => fileName.startsWith(`${chunkName}-`));
}

export default defineConfig({
  plugins: [vue()],
  resolve: {
    alias: {
      '@kicad-interop/schematic': fileURLToPath(new URL('../../packages/kicad-schematic/src/index.ts', import.meta.url)),
      '@kicad-interop/sdk': fileURLToPath(new URL('../../packages/sdk/src/index.ts', import.meta.url)),
      '@kicad-interop/symbol/disa': fileURLToPath(new URL('../../packages/kicad-symbol/src/disa/index.ts', import.meta.url)),
      '@kicad-interop/symbol': fileURLToPath(new URL('../../packages/kicad-symbol/src/index.ts', import.meta.url)),
      '@kicad-interop/core': fileURLToPath(new URL('../../packages/kicad-core/src/index.ts', import.meta.url)),
      '@kicad-interop/sexpr': fileURLToPath(new URL('../../packages/sexpr/src/index.ts', import.meta.url))
    }
  },
  build: {
    outDir: '../../dist-web',
    emptyOutDir: true,
    sourcemap: false,
    minify: 'esbuild',
    modulePreload: {
      resolveDependencies: (_filename, dependencies, { hostType }) =>
        hostType === 'html'
          ? dependencies.filter((dependency) => !isDeferredInitialPreload(dependency))
          : dependencies
    },
    // NewStroke 字形表是已知生成资产，警戒线按拆包后的最大稳定 chunk 设置。
    chunkSizeWarningLimit: 3000,
    rollupOptions: {
      output: {
        manualChunks(id) {
          // PixiJS 和 NewStroke 字形表体积较大，拆成稳定 chunk，避免主业务入口过重。
          if (id.includes('/apps/web/src/pixi/newstroke-glyphs.ts')) {
            return 'newstroke-glyphs';
          }
          if (id.includes('/node_modules/pixi.js/') || id.includes('/node_modules/@pixi/')) {
            return 'pixi';
          }
          if (id.includes('/node_modules/ant-design-vue/') || id.includes('/node_modules/@ant-design/')) {
            return 'ant-design-vue';
          }
          if (id.includes('/node_modules/fast-xml-parser/')
            || id.includes('/node_modules/xmlbuilder2/')
            || id.includes('/node_modules/zod/')) {
            return 'interop-vendors';
          }
          if (id.includes('/node_modules/vue/')) {
            return 'vue';
          }
        }
      }
    }
  },
  server: {
    host: '127.0.0.1',
    port: 5173,
    proxy: {
      '/api': {
        target: 'http://127.0.0.1:4175',
        changeOrigin: true
      }
    }
  },
  preview: {
    host: '127.0.0.1',
    port: 4173
  }
});

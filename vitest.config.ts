import { defineConfig } from 'vitest/config';
import { fileURLToPath } from 'node:url';

const workspaceAlias = {
  '@kicad-interop/sexpr': fileURLToPath(new URL('./packages/sexpr/src/index.ts', import.meta.url)),
  '@kicad-interop/core': fileURLToPath(new URL('./packages/kicad-core/src/index.ts', import.meta.url)),
  '@kicad-interop/symbol/disa': fileURLToPath(new URL('./packages/kicad-symbol/src/disa/index.ts', import.meta.url)),
  '@kicad-interop/symbol': fileURLToPath(new URL('./packages/kicad-symbol/src/index.ts', import.meta.url)),
  '@kicad-interop/schematic': fileURLToPath(new URL('./packages/kicad-schematic/src/index.ts', import.meta.url)),
  '@kicad-interop/sdk': fileURLToPath(new URL('./packages/sdk/src/index.ts', import.meta.url)),
  '@kicad-interop/api': fileURLToPath(new URL('./apps/api/src/index.ts', import.meta.url)),
  '@kicad-interop/cli': fileURLToPath(new URL('./apps/cli/src/index.ts', import.meta.url))
};

export default defineConfig({
  resolve: {
    alias: workspaceAlias
  },
  test: {
    environment: 'node',
    include: ['tests/**/*.test.ts'],
    watch: false
  }
});

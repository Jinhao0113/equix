import { defineConfig } from 'vite';
import fs from 'node:fs';
import path from 'node:path';

function copyDirSync(src: string, dest: string) {
  if (!fs.existsSync(src)) return;
  fs.mkdirSync(dest, { recursive: true });
  for (const entry of fs.readdirSync(src, { withFileTypes: true })) {
    const srcPath = path.join(src, entry.name);
    const destPath = path.join(dest, entry.name);
    if (entry.isDirectory()) {
      copyDirSync(srcPath, destPath);
    } else {
      fs.copyFileSync(srcPath, destPath);
    }
  }
}

function copyMathLiveAssets() {
  return {
    name: 'copy-mathlive-assets',
    closeBundle() {
      const mlDist = path.resolve(__dirname, 'node_modules/mathlive/dist');
      const outDir = path.resolve(__dirname, 'dist');
      copyDirSync(path.join(mlDist, 'fonts'), path.join(outDir, 'fonts'));
      copyDirSync(path.join(mlDist, 'sounds'), path.join(outDir, 'sounds'));
    },
  };
}

export default defineConfig({
  base: './',
  build: {
    outDir: 'dist',
    emptyOutDir: true,
    target: 'es2020',
    assetsInlineLimit: 4096,
    sourcemap: false,
  },
  plugins: [copyMathLiveAssets()],
  test: {
    environment: 'jsdom',
    include: ['tests/**/*.test.ts'],
  },
});

# Apostle screen gallery (T-Display C5)

Portrait design targets for LilyGO T-Display C5 Apostle chrome. Open `index.html` locally to browse PNG previews.

SVG sources of truth for firmware rasterization live in `firmware-src/components/cyd_c5/apostle/`. After SVG edits, regenerate embedded art:

```sh
cd firmware-src/components/cyd_c5/apostle
npm install sharp   # once, if needed
node generate.cjs
```

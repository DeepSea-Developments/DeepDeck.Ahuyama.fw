FROM node:24-bookworm-slim AS editor
WORKDIR /editor
COPY version.txt /version.txt
COPY web-ahuyama/package*.json ./
RUN npm ci
COPY web-ahuyama/index.html web-ahuyama/tsconfig.json web-ahuyama/vite.config.ts ./
COPY web-ahuyama/src ./src
COPY web-ahuyama/tools/package.mjs ./tools/
RUN npm run check && npm run build

FROM espressif/idf:v5.1.1
WORKDIR /home/workspace
COPY components ./components
COPY main ./main
COPY version.txt CMakeLists.txt dependencies.lock partitions.csv sdkconfig sdkconfig.defaults ./
COPY --from=editor /editor/dist/deepdeck.html.gz ./web-ahuyama/dist/
RUN /bin/bash -c 'source "$IDF_PATH/export.sh" && idf.py build'

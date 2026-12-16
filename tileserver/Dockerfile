# Serveur de tuiles BikeCopilot : interface web (zones, téléchargement, aperçu) + TileServer GL + pmtiles.
#   docker compose up -d --build     puis http://<ip-du-PC>:8080

# pmtiles (découpe des zones dans la carte du monde Protomaps), compilé pour l'architecture de la machine
FROM golang:1.25-alpine AS pmtiles
ARG PMTILES_VERSION=v1.31.2
RUN CGO_ENABLED=0 go install -trimpath -ldflags "-s -w" github.com/protomaps/go-pmtiles@${PMTILES_VERSION}

# TileServer GL (rendu MapLibre en PNG ; images amd64 et arm64, donc aussi Raspberry Pi 4/5 en 64 bits)
FROM maptiler/tileserver-gl:v5.8.0
COPY --from=pmtiles /go/bin/go-pmtiles /usr/local/bin/pmtiles
COPY styles /opt/bikecopilot/styles
COPY fonts /opt/bikecopilot/fonts
COPY manager /opt/bikecopilot/manager
ENV PORT=8080 DATA_DIR=/data APP_DIR=/opt/bikecopilot PMTILES_BIN=/usr/local/bin/pmtiles \
    TILESERVER_CMD='["node","/usr/src/app/"]'
EXPOSE 8080
VOLUME /data
ENTRYPOINT ["/bin/bash", "/opt/bikecopilot/manager/entrypoint.sh"]
HEALTHCHECK --interval=30s --timeout=5s CMD node -e "require('http').get('http://127.0.0.1:8080/api/state',r=>process.exit(r.statusCode===200?0:1)).on('error',()=>process.exit(1))"

FROM node:22-bookworm-slim
WORKDIR /opt/runner
COPY hub.cjs hub.sha256 ./
RUN sha256sum -c hub.sha256 && mkdir /data && chown node:node /data
USER node
CMD ["node", "hub.cjs"]

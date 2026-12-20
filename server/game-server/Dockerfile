# DARKNET game server (Cyber Station) — Node.js
FROM node:20-alpine

WORKDIR /app

# Dependencies first (build cache)
COPY package.json package-lock.json ./
RUN npm ci --omit=dev

# Source code
COPY src ./src

# Run as non-root user
USER node

EXPOSE 9000

HEALTHCHECK --interval=15s --timeout=5s --start-period=10s --retries=3 \
  CMD node -e "const p=process.env.PORT||9000;fetch('http://127.0.0.1:'+p+'/healthz').then(r=>process.exit(r.ok?0:1)).catch(()=>process.exit(1))"

CMD ["node", "src/index.js"]

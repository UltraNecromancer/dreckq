# 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
# Multi-stage build for the ATM switch ecosystem (issuer + switch + client).
FROM gcc:13 AS build
WORKDIR /src
COPY . .
RUN make

FROM debian:stable-slim
WORKDIR /app
COPY --from=build /src/issuer /src/acquirer_switch /src/atm_host_client ./
COPY --from=build /src/switch.docker.conf ./switch.conf
# default command (overridden per-service in docker-compose.yml)
CMD ["./issuer", "9100", "A", "/data/issuer_A.db"]

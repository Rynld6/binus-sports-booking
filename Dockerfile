FROM gcc:14 AS build
WORKDIR /src
COPY booking.c server.c ./
RUN gcc -O2 -static server.c -o booking_web

FROM debian:stable-slim
RUN apt-get update && apt-get install -y --no-install-recommends tzdata && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY --from=build /src/booking_web .
COPY web ./web
ENV TZ=Asia/Jakarta PORT=8080
USER nobody
EXPOSE 8080
CMD ["./booking_web"]

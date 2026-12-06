# Builds the poker server and runs it. Usage:
#   docker build -t poker .
#   docker run --rm -it -p 8080:8080 poker
#
# Optional arguments: port, seconds per turn, seconds between hands, e.g.
#   docker run --rm -it -p 8080:8080 poker 8080 90 4

FROM gcc:13 AS build
WORKDIR /src
COPY . .
RUN make clean && make server

FROM debian:bookworm-slim
COPY --from=build /src/build/poker_server /usr/local/bin/poker_server
EXPOSE 8080
ENTRYPOINT ["poker_server"]
CMD ["8080", "90", "4"]

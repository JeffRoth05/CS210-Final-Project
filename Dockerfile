FROM gcc:14 AS build
WORKDIR /build
COPY src/ src/
RUN g++ -std=c++17 -O2 -static -s src/main.cpp -o course_planner

FROM scratch
WORKDIR /app
COPY --from=build /build/course_planner /app/course_planner
COPY data/ /app/data/
COPY ui/ /app/ui/
USER 65532:65532
EXPOSE 8765
ENTRYPOINT ["/app/course_planner"]
CMD ["--container"]

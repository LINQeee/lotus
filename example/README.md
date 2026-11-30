# Solar station

A six-day simulation of a research station powered by solar panels, a battery and a backup generator. Edit the daily sunlight and demand in `main.lt` to try different conditions.

Run from the compiler repository root:

```sh
lotus run example/main.lt
```

For a local compiler build, use `./cmake-build-debug/lotus run example/main.lt`.

`power.lt` exports the battery class, while `weather.lt` exports forecast functions. The example uses imports, class defaults, methods, arrays, loops and compound assignments. The final backup energy used is 4 units.

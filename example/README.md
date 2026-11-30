# Lotus Coffee

Order coffee in the terminal, apply a promo code and get a receipt.

Run from the compiler repository root:

```sh
lotus run example/main.lt
```

For a local compiler build, use `./cmake-build-debug/lotus run example/main.lt`.

Type `cappuccino` twice, then `espresso`. Press Enter on an empty line to checkout and enter `LOTUS` for 10% off:

```text
────────── YOUR ORDER ───────────
  1 × espresso · 180 USD
  2 × cappuccino · 500 USD
────────────────────────────────
  Subtotal       680 USD
  LOTUS −10%     −68 USD
  TOTAL          612 USD
────────────────────────────────
  Fresh coffee. Happy coding.
```

`main.lt` handles input, `menu.lt` defines the drinks and prices, and `order.lt` tracks quantities and prints the receipt. Change the menu's names and prices together to add your own drinks. Prices use whole dollars; the discount rounds down to the nearest dollar.

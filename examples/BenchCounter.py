#!/usr/bin/env python3
"""Python bench – console, system wall clock (same n as Vertex)."""
import time

n = 100_000_000
print(f"Python counter start, n = {n}")

t0 = time.time()

s = 0
i = 0
while i < n:
    s = s + 1
    i = i + 1

t1 = time.time()
ms = int((t1 - t0) * 1000.0)

print(f"Python counter done. sum = {s}")
print(f"Elapsed ms (system clock) = {ms}")

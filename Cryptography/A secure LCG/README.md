## A secure LCG?

The main idea finding the flag is to recover the parameters of a linear congruential generator from three consecutive outputs, predict the next output, and read that number as ASCII. The twist is that the modulus is not prime and the standard "divide to get a" step is not invertible, which is why generic breaker tools error out, but the next output still comes out uniquely.

The generator is `x_{n+1} = (a*x_n + c) mod m`. The problem states the largest possible output, so the modulus is one past it: `m = 121409833232633162281`. Three consecutive outputs are given:

```
x1 = 65001687610455615650
x2 = 880901038222735
x3 = 16032398895653777
```

#### Step-1: Set up the recovery equations

From two consecutive steps:

```
x2 = a*x1 + c   (mod m)
x3 = a*x2 + c   (mod m)
```

Subtracting removes `c`:

```
x3 - x2 = a*(x2 - x1)   (mod m)   ->   a = (x3 - x2) * (x2 - x1)^-1   (mod m)
c = x2 - a*x1            (mod m)
```

#### Step-2: Handle the non-invertible modulus

`(x2 - x1)` has no inverse mod `m` because they share a factor: `gcd(x2 - x1, m) = 176180207644547`, and `m = 689123 * 176180207644547`. That shared factor is exactly what makes off-the-shelf tools throw errors. The congruence `a*(x2 - x1) = x3 - x2 (mod m)` still has solutions because the gcd divides `x3 - x2`, but there are `gcd(x2 - x1, m)` of them, about 1.76e14, far too many to enumerate.

#### Step-3: Show the next output is unique anyway

Substituting `c` into the formula for the next output cancels the dependence on `c`:

```
x4 = a*x3 + c = x2 + a*(x3 - x1)   (mod m)
```

Every candidate `a` differs from a base solution by a multiple of `m // gcd`. The term that distinguishes candidates is `(m // gcd) * (x3 - x1) mod m`, and here that term is `0`, so all candidate values of `a` give the same `x4`. The prediction is therefore uniquely determined by the three outputs, which is the whole point of the challenge.

#### Step-4: Compute and decode

Recovering one valid `a`, then `x4 = x2 + a*(x3 - x1) mod m`, gives:

```
x4 = 668251527595766771
```

The flag is the ASCII of that number, reading its decimal digits in 2-digit groups as character codes:

```
66 82 51 52 75 95 76 67 71  ->  B R 3 4 K _ L C G
```

#### Pitfalls and lessons

- Generic LCG breakers assume a prime (or at least invertible) modulus. Here `m` is composite and `x2 - x1` shares a factor with it, so the modular inverse does not exist and those tools fail with opaque errors. Solve the congruence with the gcd handled explicitly instead.
- The non-invertible step makes `a` ambiguous (about 1.76e14 solutions), which looks like the problem is underdetermined. It is not: the next output does not depend on which `a` you pick, because the ambiguity term vanishes mod `m`. Check this (compute the step between candidates) rather than assuming a unique `a`.
- Verify the recovered parameters reproduce the known outputs `x2` and `x3` before trusting `x4`.
- The decimal form of `x4` has an even digit count and every 2-digit group is a printable ASCII code, which is the confirmation the prediction is right.

#### Script

Runs on `python3` alone, no third-party packages. It recovers one valid `a` with the gcd handled, computes the unique next output, verifies it, and decodes the flag.

```python
#!/usr/bin/env python3
"""
Challenge Workflow:

Predict the next LCG output from three consecutive outputs, then read the flag as the
ASCII of that number (split the decimal digits into 2-digit groups, each an ASCII code).

The generator is x_{n+1} = (a*x_n + c) mod m. The modulus is one past the largest
possible output, so m = 121409833232633162281.

Recovering a and c from three consecutive outputs x1, x2, x3:
    x2 - x1 = a*(x2 - x1)  is not used directly; instead
    x3 - x2 = a*(x2 - x1)        (mod m)   ->   a = (x3-x2) / (x2-x1)  (mod m)
    c = x2 - a*x1                 (mod m)

Why generic LCG-breaker tools fail here: gcd(x2-x1, m) is 176180207644547 (m factors as
689123 * 176180207644547), so x2-x1 has no inverse mod m and the division errors out.
The congruence a*(x2-x1) = x3-x2 still has solutions because gcd divides x3-x2, but there
are gcd(x2-x1, m) of them, far too many to enumerate.

The key observation is that the next output does not depend on which solution for a you
pick. Substituting c:
    x4 = a*x3 + c = x2 + a*(x3 - x1)   (mod m)
All candidate a differ by a multiple of m // gcd, and (m // gcd)*(x3 - x1) = 0 (mod m)
here, so every candidate yields the same x4. x4 is therefore uniquely determined.

This script recovers one valid a (handling the non-invertible case), computes the unique
x4, verifies it reproduces x2 and x3, and decodes it. Pure python3, no third-party
packages.
"""

from math import gcd

# three consecutive outputs and the modulus (largest output + 1)
X1 = 65001687610455615650
X2 = 880901038222735
X3 = 16032398895653777
M = 121409833232633162281


def recover_next(x1, x2, x3, m):
    """Return the unique next output x4, or raise if the data is inconsistent."""
    d1 = (x2 - x1) % m
    d2 = (x3 - x2) % m
    g = gcd(d1, m)
    if d2 % g != 0:
        raise ValueError("no consistent LCG (x3-x2 not divisible by gcd(x2-x1, m))")
    m2 = m // g
    a0 = ((d2 // g) * pow((d1 // g) % m2, -1, m2)) % m2   # one solution for a (mod m2)

    # x4 = x2 + a*(x3 - x1) (mod m); independent of which a, because (m2)*(x3-x1) = 0 mod m
    step = (m2 * ((x3 - x1) % m)) % m
    if step != 0:
        raise ValueError("next output is not uniquely determined by three outputs")
    x4 = (x2 + a0 * ((x3 - x1) % m)) % m

    # cross-check with a concrete (a, c)
    a = a0
    c = (x2 - a * x1) % m
    assert (a * x1 + c) % m == x2 and (a * x2 + c) % m == x3, "recovered a,c do not fit"
    assert (a * x3 + c) % m == x4, "x4 mismatch"
    return x4


def decode_ascii(n):
    """Split the decimal digits of n into 2-digit ASCII codes and build the string."""
    s = str(n)
    if len(s) % 2:
        s = "0" + s
    return "".join(chr(int(s[i:i + 2])) for i in range(0, len(s), 2))


def main():
    x4 = recover_next(X1, X2, X3, M)
    print("next output x4 =", x4)
    msg = decode_ascii(x4)
    print("decoded ASCII  =", repr(msg))
    print()
    print("FLAG: CTFlearn{%s}" % msg)


if __name__ == "__main__":
    main()
```

Finally the flag becomes: `CTFlearn{BR34K_LCG}`
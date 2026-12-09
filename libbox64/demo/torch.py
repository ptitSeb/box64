#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
import os
import sys

# Run this demo:
# PYTHONPATH=/usr/local/share/box64/ BOX64_LOG=0 python3 libbox64/demo/torch.py

import libbox64
libbox64.init()
sys.path.insert(0, os.environ.get("X86_TORCH_WHEEL", "/tmp/torch"))

import torch

a = torch.tensor([1.0, 2.0, 3.0])
b = torch.tensor([4.0, 5.0, 6.0])
m = torch.tensor([[1.0, 2.0], [3.0, 4.0]])
print("torch version:", torch.__version__)
print("a + b =", a + b)
print("m @ m =", m @ m)

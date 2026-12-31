# DBS-TIGER

`MusicEar.mlmodelc` holds the trained weights of **DBS-TIGER** by Bingzhe Zhang, Kai Li and Xiaolin Hu, Tsinghua University, from [Learning Where to Split: Dynamic Band Splitting for Audio Source Separation](https://arxiv.org/abs/2610.14993). The [weights](https://huggingface.co/JusperLee/DBS-TIGER-DnR) and the [code](https://github.com/JusperLee/Dynamic-Band-Splitting) are released under the [Apache License 2.0](Apache-2.0.txt).

**What was changed.** `scripts/make-music-ear.py` in the Aureon.video source keeps the part that finds music, writes the network out again with fixed sizes and converts it to Core ML. The weights are the same.

The separator inside it is adapted from [TIGER](https://github.com/JusperLee/TIGER) by Kai Li, under this license:

```
MIT License

Copyright (c) 2026 Kai Li (李凯)

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

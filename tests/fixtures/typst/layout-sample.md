# Layout Sample: Báo cáo kỹ thuật

A short abstract in English, followed by Vietnamese: *Đường thẳng, mặt phẳng và thể tích khối chóp được kiểm tra ở đây.* It has **bold**, *italic*, ***both***, ~~struck~~, `inline_code()`, a [link](https://example.com) and a footnote.[^a]

## 1. Heading two

### 1.1 Heading three

#### Heading four

##### Heading five

###### Heading six

**Method**

1. First step with a fraction $\dfrac{a+b}{c}$ and $\sqrt{x^2+y^2}$.
2. Second step:
   - nested bullet with $\vec{u}\cdot\vec{v}=0$
     - third level with $\overrightarrow{AB}$, $\widehat{ABC}$, $\bar{x}$, $\hat{y}$
3. Third step.

- [x] Done task
- [ ] Open task

Term
: Definition of the term.

## 2. Equations

$$
\int_0^1 x^2\,dx = \frac13,\qquad \sum_{k=1}^{n} k = \frac{n(n+1)}{2}
$$

$$
\begin{aligned} (a+b)^2 &= a^2+2ab+b^2 \\ (a-b)^2 &= a^2-2ab+b^2 \end{aligned}
$$

$$
A=\begin{pmatrix} 1 & 2 & 3 \\ 4 & 5 & 6 \\ 7 & 8 & 9 \end{pmatrix},\quad f(x)=\begin{cases} x^2 & x\ge 0 \\ -x & x<0 \end{cases}
$$

## 3. Blocks

> A plain quotation that runs long enough to wrap onto a second line, so that its rule and indentation can be judged against the body text around it.

> [!NOTE]
> Notes carry a title and a tint.

> [!WARNING]
> Cảnh báo: kiểm tra đơn vị trước khi tính.

```cpp
#include <vector>
// A comment with a very long line: https://example.com/a/really/long/path/that/must/wrap/somewhere/in/the/page
int sum(const std::vector<int>& v) {
    int s = 0;
    for (int x : v) s += x;
    return s;
}
```

Press <kbd>Ctrl</kbd>+<kbd>S</kbd>. Water is H<sub>2</sub>O and ==highlighted==.

---

## 4. Tables

| Narrow | Table |
|---|--:|
| a | 1 |
| b | 22 |

| Run | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| Time (ms) | 12 | 14 | 11 | 19 | 13 | 12 | 15 | 14 |

| No. | Name | Value | Remark |
|---:|---|:---:|---|
| 1 | Mẫu thử 1 | $1^2=1$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 1. |
| 2 | Mẫu thử 2 | $2^2=4$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 2. |
| 3 | Mẫu thử 3 | $3^2=9$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 3. |
| 4 | Mẫu thử 4 | $4^2=16$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 4. |
| 5 | Mẫu thử 5 | $5^2=25$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 5. |
| 6 | Mẫu thử 6 | $6^2=36$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 6. |
| 7 | Mẫu thử 7 | $7^2=49$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 7. |
| 8 | Mẫu thử 8 | $8^2=64$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 8. |
| 9 | Mẫu thử 9 | $9^2=81$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 9. |
| 10 | Mẫu thử 10 | $10^2=100$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 10. |
| 11 | Mẫu thử 11 | $11^2=121$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 11. |
| 12 | Mẫu thử 12 | $12^2=144$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 12. |
| 13 | Mẫu thử 13 | $13^2=169$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 13. |
| 14 | Mẫu thử 14 | $14^2=196$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 14. |
| 15 | Mẫu thử 15 | $15^2=225$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 15. |
| 16 | Mẫu thử 16 | $16^2=256$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 16. |
| 17 | Mẫu thử 17 | $17^2=289$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 17. |
| 18 | Mẫu thử 18 | $18^2=324$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 18. |
| 19 | Mẫu thử 19 | $19^2=361$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 19. |
| 20 | Mẫu thử 20 | $20^2=400$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 20. |
| 21 | Mẫu thử 21 | $21^2=441$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 21. |
| 22 | Mẫu thử 22 | $22^2=484$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 22. |
| 23 | Mẫu thử 23 | $23^2=529$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 23. |
| 24 | Mẫu thử 24 | $24^2=576$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 24. |
| 25 | Mẫu thử 25 | $25^2=625$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 25. |
| 26 | Mẫu thử 26 | $26^2=676$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 26. |
| 27 | Mẫu thử 27 | $27^2=729$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 27. |
| 28 | Mẫu thử 28 | $28^2=784$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 28. |
| 29 | Mẫu thử 29 | $29^2=841$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 29. |
| 30 | Mẫu thử 30 | $30^2=900$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 30. |
| 31 | Mẫu thử 31 | $31^2=961$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 31. |
| 32 | Mẫu thử 32 | $32^2=1024$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 32. |
| 33 | Mẫu thử 33 | $33^2=1089$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 33. |
| 34 | Mẫu thử 34 | $34^2=1156$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 34. |
| 35 | Mẫu thử 35 | $35^2=1225$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 35. |
| 36 | Mẫu thử 36 | $36^2=1296$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 36. |
| 37 | Mẫu thử 37 | $37^2=1369$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 37. |
| 38 | Mẫu thử 38 | $38^2=1444$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 38. |
| 39 | Mẫu thử 39 | $39^2=1521$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 39. |
| 40 | Mẫu thử 40 | $40^2=1600$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 40. |
| 41 | Mẫu thử 41 | $41^2=1681$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 41. |
| 42 | Mẫu thử 42 | $42^2=1764$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 42. |
| 43 | Mẫu thử 43 | $43^2=1849$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 43. |
| 44 | Mẫu thử 44 | $44^2=1936$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 44. |
| 45 | Mẫu thử 45 | $45^2=2025$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 45. |
| 46 | Mẫu thử 46 | $46^2=2116$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 46. |
| 47 | Mẫu thử 47 | $47^2=2209$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 47. |
| 48 | Mẫu thử 48 | $48^2=2304$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 48. |
| 49 | Mẫu thử 49 | $49^2=2401$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 49. |
| 50 | Mẫu thử 50 | $50^2=2500$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 50. |
| 51 | Mẫu thử 51 | $51^2=2601$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 51. |
| 52 | Mẫu thử 52 | $52^2=2704$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 52. |
| 53 | Mẫu thử 53 | $53^2=2809$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 53. |
| 54 | Mẫu thử 54 | $54^2=2916$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 54. |
| 55 | Mẫu thử 55 | $55^2=3025$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 55. |
| 56 | Mẫu thử 56 | $56^2=3136$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 56. |
| 57 | Mẫu thử 57 | $57^2=3249$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 57. |
| 58 | Mẫu thử 58 | $58^2=3364$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 58. |
| 59 | Mẫu thử 59 | $59^2=3481$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 59. |
| 60 | Mẫu thử 60 | $60^2=3600$ | Ghi chú dài hơn để cột này phải xuống dòng khi trang hẹp, lần đo 60. |

## 5. Figure

![A raster chart](chart.png)

Closing paragraph after the figure.

[^a]: The footnote text, set smaller at the foot of the page.

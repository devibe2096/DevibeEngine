# objects.csv の列

| 列 | 意味 | 例 |
|---|---|---|
| kind | 物の種類（player, character, tree, cube, plate, ramp, cylinder, sphere, cone） | cube |
| x, y, z | 立っている場所（メートル。y が上） | 1.5,0,-2 |
| yaw_deg | 上から見た向き（度） | 90 |
| scale_x, scale_y, scale_z | 大きさの倍率 | 2,1,1.5 |
| color | 色 #RRGGBBAA（#RRGGBB や #RGB も可） | #3366CCFF |

- 1行目は列の名前。列の順番は自由で、無い列は部品の初期値になる
- 区切りはカンマ（タブ・セミコロンも読める）。Excel の UTF-8 CSV もそのまま読める
- 知らない kind の行は飛ばして、何行飛ばしたかを知らせる

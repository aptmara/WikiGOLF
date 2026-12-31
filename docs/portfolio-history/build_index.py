import csv, json, sys
base = sys.argv[1]
rows = []
with open(base + "/data/size_daily.csv", encoding="utf-8") as f:
    for r in csv.DictReader(f):
        o = {"date": r["date"], "commit": r["commit"]}
        for k in ["total_B","data_B","assets_B","legacy_asset_B","src_resources_data_B","libs_B","thirdparty_B","src_B","docs_B","promo_B","other_B"]:
            o[k] = int(r[k])
        rows.append(o)
t = open(base + "/index.template.html", encoding="utf-8").read()
t = t.replace("/*SIZE_DATA*/[]", json.dumps(rows, separators=(",", ":")))
open(base + "/index.html", "w", encoding="utf-8").write(t)
print(len(rows), "rows;", len(t), "chars")

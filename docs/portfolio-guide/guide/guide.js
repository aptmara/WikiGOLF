// guide.css の色で Mermaid の図を描く。ネットにつながっていなくても動くよう、同梱の mermaid.min.js を使う。
const css = getComputedStyle(document.documentElement);
const v = name => css.getPropertyValue(name).trim();
mermaid.initialize({
  startOnLoad: true,
  theme: "base",
  securityLevel: "strict",
  fontFamily: v("--sans"),
  themeVariables: {
    fontSize: "16px",
    primaryColor: v("--main-pale"), primaryBorderColor: v("--main-mid"), primaryTextColor: v("--ink"),
    secondaryColor: v("--mark-pale"), secondaryBorderColor: v("--mark"),
    tertiaryColor: v("--card"), tertiaryBorderColor: v("--line"),
    lineColor: v("--main"), textColor: v("--ink"),
    clusterBkg: v("--tint"), clusterBorder: v("--main-mid"),
    noteBkgColor: v("--mark-pale"), noteBorderColor: v("--mark"),
    actorBkg: v("--main-pale"), actorBorder: v("--main-mid"), signalColor: v("--main"),
    edgeLabelBackground: "#ffffff"
  },
  flowchart: { curve: "basis", padding: 10, nodeSpacing: 34, rankSpacing: 28 },
  sequence: { mirrorActors: false }
});

"""Gabarit commun des manuels, repris du manuel Mid Recover (docs/build_manual.py)."""
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.enums import TA_LEFT
from reportlab.platypus import (BaseDocTemplate, PageTemplate, Frame, Paragraph, Spacer, Image,
                                Table, TableStyle, PageBreak, NextPageTemplate)
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont

F = "/usr/share/fonts/truetype/dejavu/"
pdfmetrics.registerFont(TTFont("Body", F + "DejaVuSans.ttf"))
pdfmetrics.registerFont(TTFont("BodyB", F + "DejaVuSans-Bold.ttf"))
pdfmetrics.registerFont(TTFont("BodyI", F + "DejaVuSans-Oblique.ttf"))
pdfmetrics.registerFontFamily("Body", normal="Body", bold="BodyB", italic="BodyI", boldItalic="BodyB")

INK = colors.HexColor("#1d1d22")
GREY = colors.HexColor("#6b6b73")
LIGHT = colors.HexColor("#f2f3f2")

BRAND = "DIETCOKE AUDIO"


class Manual:
    def __init__(self, name, version, tagline, formats, accent="#a5631b", header="#e4efe9"):
        self.name, self.version = name, version
        self.accent = colors.HexColor(accent)
        self.header = colors.HexColor(header)
        self.S = []
        a = self.accent
        self.body = ParagraphStyle("body", fontName="Body", fontSize=10.5, leading=15.5, textColor=INK, spaceAfter=7, alignment=TA_LEFT)
        self.small = ParagraphStyle("small", parent=self.body, fontSize=9, leading=12.5, textColor=GREY)
        self.h1s = ParagraphStyle("h1", fontName="BodyB", fontSize=19, leading=24, textColor=INK, spaceBefore=4, spaceAfter=10, keepWithNext=1)
        self.h2s = ParagraphStyle("h2", fontName="BodyB", fontSize=13, leading=17, textColor=a, spaceBefore=12, spaceAfter=5, keepWithNext=1)
        self.cell = ParagraphStyle("cell", parent=self.body, fontSize=9, leading=12, spaceAfter=0)
        self.cellb = ParagraphStyle("cellb", parent=self.cell, fontName="BodyB")
        self.notes = ParagraphStyle("note", parent=self.body, fontSize=9.8, leading=14, backColor=LIGHT,
                                    borderPadding=(8, 10, 8, 10), leftIndent=10, rightIndent=10, spaceBefore=6, spaceAfter=12)
        S = self.S
        S.append(Spacer(1, 70 * mm))
        S.append(Paragraph(BRAND, ParagraphStyle("c1", fontName="BodyB", fontSize=30, leading=36, textColor=INK)))
        S.append(Paragraph(name.upper(), ParagraphStyle("c2", fontName="BodyB", fontSize=34, leading=42, textColor=a)))
        S.append(Spacer(1, 8))
        S.append(Paragraph(f"Manuel d'utilisation — version {version}", ParagraphStyle("c3", fontName="Body", fontSize=14, leading=20, textColor=GREY)))
        S.append(Spacer(1, 18))
        S.append(Paragraph(tagline + "<br/>" + formats, ParagraphStyle("c4", parent=self.body, fontSize=11, leading=16, textColor=GREY)))
        S.append(NextPageTemplate("main"))
        S.append(PageBreak())

    # --- blocs
    def p(self, t): self.S.append(Paragraph(t, self.body))
    def h1(self, t): self.S.append(Paragraph(t, self.h1s))
    def h2(self, t): self.S.append(Paragraph(t, self.h2s))
    def note(self, t): self.S.append(Paragraph(t, self.notes))
    def sm(self, t): self.S.append(Paragraph(t, self.small))
    def brk(self): self.S.append(PageBreak())
    def space(self, h=10): self.S.append(Spacer(1, h))

    def image(self, path, w, h, caption=None):
        width = 170 * mm
        self.S.append(Image(path, width=width, height=width * h / w))
        if caption:
            self.S.append(Paragraph(caption, self.small))

    def table(self, rows, widths):
        data = [[Paragraph(c, self.cellb if i == 0 else self.cell) for c in r] for i, r in enumerate(rows)]
        t = Table(data, colWidths=[w * mm for w in widths], repeatRows=1)
        t.setStyle(TableStyle([
            ("BACKGROUND", (0, 0), (-1, 0), self.header),
            ("VALIGN", (0, 0), (-1, -1), "TOP"),
            ("LINEBELOW", (0, 0), (-1, -1), 0.4, colors.HexColor("#d5d7d5")),
            ("TOPPADDING", (0, 0), (-1, -1), 5), ("BOTTOMPADDING", (0, 0), (-1, -1), 5),
            ("LEFTPADDING", (0, 0), (-1, -1), 6), ("RIGHTPADDING", (0, 0), (-1, -1), 6),
        ]))
        self.S.append(t)
        self.S.append(Spacer(1, 10))

    def install(self, vst3_name, au=False, jsfx=None, extra=None):
        self.h1("2. Installation")
        self.p(f"<b>Windows.</b> Décompressez le zip, puis copiez <i>{vst3_name}.vst3</i> dans "
               "<i>C:\\Program Files\\Common Files\\VST3</i>. Relancez ensuite le scan des plugins de votre DAW.")
        mac = (f"<b>macOS.</b> Copiez le fichier <i>.vst3</i> dans <i>~/Library/Audio/Plug-Ins/VST3</i>")
        if au:
            mac += (" et, pour Logic ou les hôtes AU, le fichier <i>.component</i> dans "
                    "<i>~/Library/Audio/Plug-Ins/Components</i>")
        mac += (". La version macOS est universelle (Apple Silicon et Intel). Le plugin n'est pas signé par Apple : lancez "
                "une fois dans le Terminal <i>xattr -dr com.apple.quarantine</i> suivi du chemin du plugin, sinon macOS "
                "refusera de le charger.")
        self.p(mac)
        if jsfx:
            self.p(f"<b>REAPER (JSFX).</b> Placez <i>{jsfx}</i> dans le dossier Effects de REAPER (Options &gt; Show REAPER "
                   "resource path), puis rafraîchissez la liste des effets.")
        if extra:
            self.p(extra)
        self.sm("Les versions VST3 se compilent automatiquement à chaque modification du dépôt GitHub du projet, "
                "dans l'onglet Actions.")

    def build(self, out):
        name = self.name
        accent = self.accent

        def cover(c, d):
            c.saveState()
            c.setFillColor(colors.HexColor("#151517"))
            c.rect(0, A4[1] - 52 * mm, A4[0], 52 * mm, fill=1, stroke=0)
            c.setFillColor(accent)
            c.rect(0, A4[1] - 54 * mm, A4[0], 2 * mm, fill=1, stroke=0)
            c.restoreState()

        def page(c, d):
            c.saveState()
            c.setFont("Body", 8.5)
            c.setFillColor(GREY)
            c.drawString(20 * mm, 12 * mm, f"{name} — Manuel")
            c.drawRightString(A4[0] - 20 * mm, 12 * mm, str(d.page))
            c.setStrokeColor(colors.HexColor("#d5d7d5"))
            c.setLineWidth(0.5)
            c.line(20 * mm, 16 * mm, A4[0] - 20 * mm, 16 * mm)
            c.restoreState()

        doc = BaseDocTemplate(out, pagesize=A4, leftMargin=20 * mm, rightMargin=20 * mm, topMargin=20 * mm,
                              bottomMargin=22 * mm, title=f"{name} — Manuel", author="Dietcoke audio")
        fr = Frame(doc.leftMargin, doc.bottomMargin, doc.width, doc.height, id="f")
        doc.addPageTemplates([PageTemplate(id="cover", frames=[fr], onPage=cover),
                              PageTemplate(id="main", frames=[fr], onPage=page)])
        doc.build(self.S)

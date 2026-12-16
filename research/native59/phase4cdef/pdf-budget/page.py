"""One page with two files under a PDF 1.7 EmbeddedFiles name tree."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4cdef/pdf-budget/page.py: refusing python -O; its checks are assert statements')
import zlib


def one_page(A, B):
    def stream(data, attrs=b''):
        return (b'<< /Length %d ' % len(data) + attrs + b' >>\nstream\n' +
                data + b'\nendstream')

    ef = b'/Type /EmbeddedFile /Filter /FlateDecode'
    objects = [
        b'<< /Type /Catalog /Pages 2 0 R /Names << /EmbeddedFiles << /Names '
        b'[(blank.bin) 7 0 R (items.txt) 8 0 R] >> >> >>',
        b'<< /Type /Pages /Count 1 /Kids [3 0 R] >>',
        b'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources '
        b'<< /Font << /F1 9 0 R >> >> /Contents 4 0 R >>',
        stream(b'BT /F1 16 Tf 72 720 Td (Two synthetic attachments) Tj ET'),
        stream(A, ef),
        stream(B, ef),
        b'<< /Type /Filespec /F (blank.bin) /EF << /F 5 0 R >> >>',
        b'<< /Type /Filespec /F (items.txt) /EF << /F 6 0 R >> >>',
        b'<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>',
    ]
    doc = b'%PDF-1.7\n%\xe2\xe3\xcf\xd3\n'
    offsets = []
    for i, obj in enumerate(objects, 1):
        offsets.append(len(doc))
        doc += b'%d 0 obj\n' % i + obj + b'\nendobj\n'
    pos = len(doc)
    doc += b'xref\n0 10\n0000000000 65535 f \n'
    for offset in offsets:
        doc += b'%010d 00000 n \n' % offset
    doc += b'trailer\n<< /Size 10 /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n' % pos
    xref = int(doc.split(b'startxref\n')[-1].splitlines()[0])
    assert doc[xref:].startswith(b'xref\n0 10\n')
    for idx, row in enumerate(doc[xref:].splitlines()[3:12], 1):
        assert doc[int(row[:10]):].startswith(b'%d 0 obj\n' % idx)
    for payload in [A, B]:
        assert b'stream\n' + payload + b'\nendstream' in doc
        assert zlib.decompress(payload)
    return doc

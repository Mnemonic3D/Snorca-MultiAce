"""Round-trip standard object and face colors through the Munch analysis/review path."""
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from xml.etree import ElementTree as ET
from zipfile import ZipFile


ENGINE = Path(os.environ.get("SNORCA_MUNCH_ENGINE") or Path(__file__).resolve().parents[1] / "resources" / "muncher").resolve()
sys.path.insert(0, str(ENGINE))
sys.modules["orca"] = None
import mange_3mf_any as munch


CORE = "http://schemas.microsoft.com/3dmanufacturing/core/2015/02"
MATERIALS = "http://schemas.microsoft.com/3dmanufacturing/material/2015/02"
PRODUCTION = "http://schemas.microsoft.com/3dmanufacturing/production/2015/06"
RGB = ["#BB1144", "#00CC88", "#2255DD"]
MAIN = "3D/3dmodel.model"
CHILD = "3D/Objects/parts.model"
MESH = ('<mesh><vertices><vertex x="0" y="0" z="0"/><vertex x="10" y="0" z="0"/>'
        '<vertex x="0" y="10" z="0"/><vertex x="0" y="0" z="10"/></vertices>'
        '<triangles><triangle v1="0" v2="1" v3="2"/>'
        '<triangle v1="0" v2="3" v3="1" pid="7" p1="1" p2="1" p3="1"/>'
        '<triangle v1="0" v2="2" v3="3"/><triangle v1="1" v2="3" v3="2"/>'
        '</triangles></mesh>')


def source(external=False, materials=False):
    if materials:
        items = ''.join(f'<base name="ink" displaycolor="{c}FF"/>' for c in RGB)
        group = f'<basematerials id="7">{items}</basematerials>'
    else:
        items = ''.join(f'<m:color color="{c}FF"/>' for c in RGB)
        group = f'<m:colorgroup id="7">{items}</m:colorgroup>'
    parts = group + ''.join(f'<object id="{i}" pid="7" pindex="{idx}">{MESH}</object>'
                            for i, idx in [(1, 0), (2, 2)])
    path = f' p:path="/{CHILD}"' if external else ''
    assembly = (f'<object id="3"><components><component objectid="1"{path}/>'
                f'<component objectid="2"{path} transform="1 0 0 0 1 0 0 0 1 12 0 0"/>'
                '</components></object>')
    def model(resources, build):
        return (f'<model xmlns="{CORE}" xmlns:m="{MATERIALS}" xmlns:p="{PRODUCTION}">'
                f'<resources>{resources}</resources><build>{build}</build></model>')
    buf = io.BytesIO()
    with ZipFile(buf, 'w') as z:
        types = 'http://schemas.openxmlformats.org/package/2006/content-types'
        relns = 'http://schemas.openxmlformats.org/package/2006/relationships'
        modeltype = 'http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel'
        z.writestr('[Content_Types].xml', f'<Types xmlns="{types}">'
                   '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
                   '<Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>'
                   '</Types>')
        def relationship(target):
            return (f'<Relationships xmlns="{relns}"><Relationship Id="rel0" '
                    f'Target="/{target}" Type="{modeltype}"/></Relationships>')
        z.writestr('_rels/.rels', relationship(MAIN))
        z.writestr(MAIN, model(('' if external else parts) + assembly, '<item objectid="3"/>'))
        if external:
            z.writestr(CHILD, model(parts, ''))
            z.writestr('3D/_rels/3dmodel.model.rels', relationship(CHILD))
    return buf.getvalue()


class TestMunchColors(unittest.TestCase):
    def round_trip(self, external=False, materials=False):
        template = munch.default_u1_template()
        src = munch.Source3MF(source(external, materials))
        report = munch.analyze(src, template, with_thumbs=False)
        result, = munch.convert(src, template, report['files'])
        with ZipFile(io.BytesIO(result['data'])) as z:
            mesh = ET.fromstring(z.read(CHILD if external else MAIN))
            cfg = json.loads(z.read(munch.PROJECT_CFG))
            layout = ET.fromstring(z.read(munch.MODEL_CFG))
        for part, expected in zip(layout.findall('object/part'), (RGB[0], RGB[2]), strict=True):
            index = int(part.find("metadata[@key='extruder']").get('value')) - 1
            self.assertEqual(cfg['filament_colour'][index], expected)
        for obj in mesh.findall('.//{*}object[@pid]'):
            triangles = obj.findall('.//{*}triangle')
            override = triangles[1]
            self.assertEqual(tuple(override.get(k) for k in ('pid', 'p1', 'p2', 'p3')),
                             ('7', '1', '1', '1'))
            state, = munch.paint_leaf_states(override.get('paint_color'))
            self.assertEqual(cfg['filament_colour'][state - 1], RGB[1])
        self.assertEqual(len(mesh.findall('.//{*}object[@pid]')), 2)
        self.assertEqual(set(RGB), {f['color'] for f in report['filaments']})
        return result['data']

    def test_color_group_faces_and_parts(self):
        self.round_trip()

    def test_base_material_faces_and_parts(self):
        self.round_trip(materials=True)

    def test_external_components(self):
        self.round_trip(external=True)

    def test_native_feature_override(self):
        part = ET.fromstring('<part><metadata key="extruder" value="2"/>'
                             '<metadata key="inner_wall_filament" value="1"/></part>')
        munch._remap_metadata_elems(part, {1: 4, 2: 3}, snorca_target=True, snorca_source=True)
        features = {item.get('key'): item.get('value') for item in part.findall('metadata')}
        self.assertEqual(features['inner_wall_filament'], '4')
        self.assertEqual(features['wall_filament'], '3')
        self.assertEqual(features['solid_infill_filament'], '3')
        self.assertEqual(features['sparse_infill_filament'], '3')

    @unittest.skipUnless(os.getenv('SNORCA_SLICE_BIN') and os.getenv('SNORCA_U1_PROJECT'),
                         'requires native slicer and a configured U1 reference project')
    def test_sliced_gcode_uses_part_and_face_filaments(self):
        with ZipFile(os.environ['SNORCA_U1_PROJECT']) as ref:
            cfg = json.loads(ref.read(munch.PROJECT_CFG))
        template = munch.Template(cfg, 'Snapmaker_Orca-2.4.1', None, source='current')
        src = munch.Source3MF(source(external=True))
        plan = munch.analyze(src, template, with_thumbs=False)
        converted, = munch.convert(src, template, plan['files'])
        with tempfile.TemporaryDirectory() as folder:
            d = Path(folder)
            (d / 'input.3mf').write_bytes(converted['data'])
            subprocess.run([os.environ['SNORCA_SLICE_BIN'], '--datadir', str(d / 'profile'),
                            '--slice', '0', '--export-3mf', str(d / 'sliced.3mf'), str(d / 'input.3mf')],
                           cwd=d, check=True, capture_output=True, timeout=120)
            with ZipFile(d / 'sliced.3mf') as z:
                info = ET.fromstring(z.read('Metadata/slice_info.config'))
                gcode = z.read('Metadata/plate_1.gcode').decode().splitlines()
            used = {f.get('color'): int(f.get('id')) - 1 for f in info.findall('plate/filament')
                    if float(f.get('used_m')) > 0}
            self.assertEqual(set(used), set(RGB))
            for tool in used.values():
                self.assertIn(f'T{tool}', gcode)

    @unittest.skipUnless(sys.platform.startswith('linux'), 'Linux desktop entry point')
    def test_desktop_analyze_review_reopen(self):
        with tempfile.TemporaryDirectory() as folder:
            d = Path(folder)
            project, settings, choices, out = (d / name for name in
                ('model.3mf', 'settings.json', 'choices.json', 'converted.3mf'))
            project.write_bytes(source(external=True))
            config = dict(munch.default_u1_template().config, version='2.4.1')
            settings.write_text(json.dumps(config))
            command = [sys.executable, '-B', str(ENGINE / 'convert')]
            report = json.loads(subprocess.check_output(
                command + ['--analyze-settings', project, settings], text=True))
            slots = [s for s in report['files'][0]['slots'] if s['src']]
            self.assertEqual(set(RGB), {s['color'] for s in slots})
            choices.write_text(json.dumps(dict(signature=report['signature'], author=[],
                supports=False, slots=[dict(base=s['base'], color=s['color']) for s in slots])))
            subprocess.run(command + ['--review-settings', project, settings, out, choices],
                           check=True, capture_output=True)
            reopened = munch.Source3MF(out.read_bytes())
            self.assertEqual(set(RGB), {reopened.filament(i)['color'] for i in reopened.plates[0].filaments})
            with ZipFile(out) as z:
                geom = ET.fromstring(z.read(CHILD))
            for part, expected in zip(reopened.objects['3'].parts, (RGB[0], RGB[2]), strict=True):
                self.assertEqual(reopened.filament(part.extruder)['color'], expected)
                override = geom.find(f".//{{*}}object[@id='{part.id}']//{{*}}triangle[@p1='1']")
                state, = munch.paint_leaf_states(override.get('paint_color'))
                self.assertEqual(reopened.filament(state)['color'], RGB[1])


if __name__ == '__main__':
    unittest.main()

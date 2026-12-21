"""Run a two-plate conversion through a packaged Windows Munch AppContainer."""
import base64
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET
from zipfile import ZipFile, ZIP_DEFLATED


def fixture(root):
    project = root / "Two plates.3mf"
    settings = root / "target.json"
    target = {"version": "2.4.1", "printer_model": "Snapmaker U1", "printer_settings_id": "Snapmaker U1 (0.4 nozzle)",
              "filament_colour": ["#4488FF"], "filament_type": ["PLA"], "filament_settings_id": ["Generic PLA"],
              "nozzle_diameter": ["0.4"], "printable_area": ["0x0", "256x0", "256x256", "0x256"]}
    settings.write_text(json.dumps(target), encoding="utf-8")
    vertices = '<vertices><vertex x="0" y="0" z="0"/><vertex x="4" y="0" z="0"/><vertex x="0" y="4" z="0"/><vertex x="0" y="0" z="4"/></vertices>'
    triangles = '<triangles>' + ''.join(f'<triangle v1="{a}" v2="{b}" v3="{c}"/>' for a,b,c in
                                         [(0,2,1),(0,1,3),(1,2,3),(2,0,3)]) + '</triangles>'
    objects = ''.join(f'<object id="{i}" type="model"><mesh>{vertices}{triangles}</mesh></object>' for i in (1, 2))
    model = ('<?xml version="1.0"?><model unit="millimeter" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">'
             f'<resources>{objects}</resources><build><item objectid="1"/><item objectid="2" '
             'transform="1 0 0 0 1 0 0 0 1 307 0 0"/></build></model>')
    plates = ''.join(f'<plate><metadata key="plater_id" value="{i}"/><metadata key="plater_name" value="Plate {i}"/>'
                     f'<model_instance><metadata key="object_id" value="{i}"/><metadata key="instance_id" value="0"/>'
                     '</model_instance></plate>' for i in (1, 2))
    with ZipFile(project, 'w', ZIP_DEFLATED) as z:
        z.writestr('3D/3dmodel.model', model)
        thumbnail = base64.b64decode('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGNw6fgPAALfAczsyfNNAAAAAElFTkSuQmCC')
        for plate_id in (1, 2):
            z.writestr(f'Metadata/plate_{plate_id}_small.png', thumbnail)
        z.writestr('Metadata/model_settings.config', '<config>' + plates + '</config>')
        z.writestr('Metadata/project_settings.config', json.dumps(dict(target, printer_model="Source printer")))
    return project, settings


def check(root, launch):
    project, settings = fixture(root)
    analyzed = launch('--analyze-settings', project, settings)
    assert analyzed.returncode == 0, analyzed.stderr
    preview = json.loads(analyzed.stdout)
    assert len(preview['plates']) == 2
    assert any(len(base64.b64decode(plate['pixels'])) == 64 * 64 * 3 for plate in preview['plates'] if 'pixels' in plate)
    options = root / 'Review.json'
    options.write_text(json.dumps({'signature': preview['signature'], 'supports': False, 'author': [],
                                  'slots': [{'base': slot['base'], 'color': '#FF3399'} for slot in
                                            preview['files'][0]['slots'] if slot['src']]}), encoding='utf-8')
    output = root / 'Converted.3mf'
    converted = launch('--review-settings', project, settings, output, options)
    assert converted.returncode == 0, converted.stderr
    with ZipFile(output) as z:
        assert z.testzip() is None
        config = json.loads(z.read('Metadata/project_settings.config'))
        assert config['printer_model'] == 'Snapmaker U1'
        assert '#FF3399' in config['filament_colour']
        assert len(ET.fromstring(z.read('Metadata/model_settings.config')).findall('plate')) == 2
    before = output.read_bytes()
    assert launch('--active-settings', project, settings, output).returncode != 0
    assert output.read_bytes() == before
    invalid = root / 'Malformed.3mf'
    invalid.write_bytes(b'broken project')
    rejected = root / 'Rejected.3mf'
    assert launch('--active-settings', invalid, settings, rejected).returncode != 0 and not rejected.exists()
    # Exercise the same reviewed source-color fixture as Linux in the real packed worker.
    from test_munch_color_retention import CHILD, RGB, munch, source
    colored = root / 'External color components.3mf'
    colored.write_bytes(source(external=True))
    color_output = root / 'Preserved colors.3mf'
    result = launch('--active-settings', colored, settings, color_output)
    assert result.returncode == 0, result.stderr
    with ZipFile(color_output) as z:
        config = json.loads(z.read('Metadata/project_settings.config'))
        layout = ET.fromstring(z.read('Metadata/model_settings.config'))
        mesh = ET.fromstring(z.read(CHILD))
        for part, expected in zip(layout.findall('object/part'), (RGB[0], RGB[2]), strict=True):
            index = int(part.find("metadata[@key='extruder']").get('value')) - 1
            assert config['filament_colour'][index] == expected
        objects = mesh.findall('.//{*}object[@pid]')
        assert len(objects) == 2
        for obj in objects:
            override = obj.findall('.//{*}triangle')[1]
            state, = munch.paint_leaf_states(override.get('paint_color'))
            assert config['filament_colour'][state - 1] == RGB[1]
    print("Two plates, thumbnails, reviewed color, target printer, overwrite, invalid input and preserved component/face color checks passed")


if __name__ == '__main__':
    install = Path(sys.argv[1]).resolve()
    def run(*args):
        return subprocess.run([str(install / 'runtime' / 'python.exe'), '-I', '-B', '-X', 'utf8',
                               str(install / 'windows_runner.pyz'), *map(str, args)],
                              capture_output=True, text=True, encoding='utf-8', timeout=110)
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp), run)

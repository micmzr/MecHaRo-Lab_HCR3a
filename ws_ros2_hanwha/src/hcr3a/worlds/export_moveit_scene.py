import mujoco
from scipy.spatial.transform import Rotation


def export_mujoco_to_moveit_scene(
    xml_path, output_scene_path, ignore_keywords=('hcr3a', 'floor', 'plane', 'pool_red_block', 'pool_blue_block')
):
  model = mujoco.MjModel.from_xml_path(xml_path)
  data = mujoco.MjData(model)
  mujoco.mj_forward(model, data)

  lines = ['mujoco_exported_scene']

  for i in range(model.ngeom):
    name = mujoco.mj_id2name(model, mujoco.mjtObj.mjOBJ_GEOM, i)
    if not name:
      name = f'obstacle_{i}'

    # Pomijamy niechciane obiekty (np. samego robota lub podłogę)
    if any(kw in name.lower() for kw in ignore_keywords):
      continue

    geom_type = model.geom_type[i]
    size = model.geom_size[i]
    pos = data.geom_xpos[i]
    mat = data.geom_xmat[i].reshape(3, 3)
    quat = Rotation.from_matrix(mat).as_quat()  # Kolejność: x, y, z, w
    rgba = model.geom_rgba[i]

    if geom_type == mujoco.mjtGeom.mjGEOM_BOX:
      shape_str = 'box'
      # Pełne wymiary: X Y Z
      dim_str = f'{size[0]*2:.4f} {size[1]*2:.4f} {size[2]*2:.4f}'
    elif geom_type == mujoco.mjtGeom.mjGEOM_CYLINDER:
      shape_str = 'cylinder'
      # MuJoCo: size[0] = promień, size[1] = połowa wysokości
      # MoveIt: wysokość promień
      height = size[1] * 2.0
      radius = size[0]
      dim_str = f'{radius:.4f} {height:.4f}'
    elif geom_type == mujoco.mjtGeom.mjGEOM_SPHERE:
      shape_str = 'sphere'
      # Promień kuli
      dim_str = f'{size[0]:.4f}'
    else:
      # Pomijamy płaszczyzny (plane) i nieobsługiwane kształty
      continue

    lines.append(f'* {name}')
    lines.append('1')  # Liczba kształtów w tym obiekcie
    lines.append(shape_str)
    lines.append(dim_str)
    lines.append(f'{pos[0]:.4f} {pos[1]:.4f} {pos[2]:.4f}')
    lines.append(f'{quat[0]:.4f} {quat[1]:.4f} {quat[2]:.4f} {quat[3]:.4f}')
    lines.append(f'{rgba[0]:.2f} {rgba[1]:.2f} {rgba[2]:.2f} {rgba[3]:.2f}')

  lines.append('.')

  with open(output_scene_path, 'w') as f:
    f.write('\n'.join(lines) + '\n')

  print(f'Pomyślnie wyeksportowano scenę do pliku: {output_scene_path}')


# Przykład użycia:
export_mujoco_to_moveit_scene('scene.xml', 'moveit_scene.scene')



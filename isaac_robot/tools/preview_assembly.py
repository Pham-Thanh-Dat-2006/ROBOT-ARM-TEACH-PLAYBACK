"""Diagnostic CAD preview, including a closer view of the motor installation."""
import json
from pathlib import Path
import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Poly3DCollection


def main():
    root=Path(__file__).resolve().parents[1]
    assembly=json.loads((root/'exports/assembly.json').read_text())
    fig=plt.figure(figsize=(13,8))
    main_ax=fig.add_subplot(121,projection='3d');base_ax=fig.add_subplot(122,projection='3d')
    colors=plt.get_cmap('tab20')
    for index,body in enumerate(assembly['bodies']):
        mesh=json.loads((root/'exports'/body['mesh']).read_text())
        vertices=np.array(mesh['vertices']);triangles=np.array(mesh['indices']).reshape(-1,3)
        triangles=triangles[::max(1,len(triangles)//10000)]
        color=colors(index%20)
        if body['source']=='stepper':color=(0.14,0.15,0.18,1) if body['source_index']==0 else (0.75,0.77,0.80,1)
        main_ax.add_collection3d(Poly3DCollection(vertices[triangles],facecolor=color,edgecolor='none'))
        if body['link'] in ['base','shoulder_mount']:
            base_ax.add_collection3d(Poly3DCollection(vertices[triangles],facecolor=color,edgecolor='none'))
    main_ax.set(xlim=(-.12,.12),ylim=(-.4,.1),zlim=(0,.4),title='Assembled robot')
    main_ax.set_box_aspect((.24,.5,.4));main_ax.view_init(22,155)
    base_ax.set(xlim=(-.075,.075),ylim=(-.075,.075),zlim=(0,.15),title='NEMA 17 below the base (ideal 1:1 drive)')
    base_ax.set_box_aspect((1,1,1));base_ax.view_init(15,155)
    for ax in [main_ax,base_ax]:
        ax.set_xlabel('X (m)');ax.set_ylabel('Y (m)');ax.set_zlabel('Z (m)')
    fig.tight_layout();fig.savefig(root/'assembly_preview.png',dpi=160)
    print('Saved assembly_preview.png')


if __name__=='__main__':main()

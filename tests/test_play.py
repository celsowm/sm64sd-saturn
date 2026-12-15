"""Synthetic KCL and native locomotion regressions; optional real-ROM checks."""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import contextlib
import io
import json
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from sm64ds_pipeline.kcl import decode_kcl
from sm64ds_pipeline.common import FormatError


def fixture():
    # A right triangle 64 world units wide, with an overlapping dummy prism.
    header=struct.pack('<4I',56,68,76,108)+bytes(40)
    return (header+struct.pack('<3i',0,0,0)+
            struct.pack('<12h',0,1024,0,0,0,-1024,-1024,0,0,724,0,724)+
            struct.pack('<i6H',64000*724,0,0,1,2,3,7))


class PlayTests(unittest.TestCase):
    @unittest.skipUnless(os.getenv('SM64DS_ROM'),'local ROM absent')
    def test_default_mario_clips_are_normal_gameplay_assets(self):
        from sm64ds_pipeline.cli import main
        from sm64ds_pipeline.filesystem import Filesystem, Narc
        fs=Filesystem.from_file(Path(os.environ['SM64DS_ROM']))
        archive=Narc(fs.read('ARCHIVE/arc0.narc'))
        for i,name in ((179,'wait'),(180,'walk'),(145,'run'),(120,'jump')):
            self.assertEqual(archive.names[i],f'data/player/{name}.bca')
        with tempfile.TemporaryDirectory() as tmp:
            with contextlib.redirect_stdout(io.StringIO()):
                main(['--rom',os.environ['SM64DS_ROM'],'--out',tmp])
            report=json.loads((Path(tmp)/'mario_preview.json').read_text())
            self.assertEqual(report['source_clips'],{
                'idle':'ARCHIVE/arc0.narc:179','walk':'ARCHIVE/arc0.narc:180',
                'run':'ARCHIVE/arc0.narc:145','jump':'ARCHIVE/arc0.narc:120'})

    def test_prism_scale_normal_and_attribute(self):
        p,=decode_kcl(fixture())
        self.assertEqual(p.vertices,((0,0,0),(0,0,64),(64,0,0)))
        self.assertEqual(p.normal,(0,1,0))
        self.assertEqual(p.attribute,7)

    def test_bad_kcl_offsets_and_indices_fail_closed(self):
        for offset,value in ((0,200),(100,9999)):
            b=bytearray(fixture())
            struct.pack_into('<I' if offset==0 else '<H',b,offset,value)
            with self.assertRaises(FormatError):decode_kcl(b)
        with self.assertRaises(FormatError):decode_kcl(fixture()[:-1])

    def test_normal_table_alignment_padding_is_accepted(self):
        b=fixture()
        padded=bytearray(b[:92]+b'\0\0'+b[92:])
        struct.pack_into('<2I',padded,8,78,110)
        p,=decode_kcl(bytes(padded))
        self.assertEqual(p.attribute,7)

    def test_degenerate_prism_is_dropped_and_counted(self):
        b=bytearray(fixture())
        extra=struct.pack('<i6H',64000,0,0,0,0,0,9)
        struct.pack_into('<I',b,12,124)
        stats={}
        prisms=decode_kcl(bytes(b)+extra,stats=stats)
        self.assertEqual(len(prisms),1)
        self.assertEqual(stats['degenerate'],[(108,9)])

    @unittest.skipUnless(shutil.which('cc'),'C compiler missing')
    def test_native_player_contacts_and_lifecycle(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)
            (path/'saturn').mkdir()
            (path/'saturn/math3d.h').write_text('#pragma once\n#include <stdint.h>\ntypedef struct {int32_t x,y,z;} sat_vec3_t;\ntypedef struct {int32_t m[16];} sat_mat4_t;\n')
            (path/'saturn/math2d.h').write_text('#pragma once\n#include <stdint.h>\ntypedef uint16_t sat_angle16_t;\nsat_angle16_t sat_atan2_16(int32_t y,int32_t x);\nint32_t sat_sin_deg(int32_t);int32_t sat_cos_deg(int32_t);\n')
            (path/'sincos.c').write_text('#include <math.h>\n#include <stdint.h>\nuint16_t sat_atan2_16(int32_t y,int32_t x){double a=atan2((double)y,(double)x);long v=lround(a/(2*M_PI)*65536.0);return (uint16_t)v;}\nint32_t sat_sin_deg(int32_t d){return (int32_t)lround(sin(d/65536.0*M_PI/180.0)*65536.0);}\nint32_t sat_cos_deg(int32_t d){return (int32_t)lround(cos(d/65536.0*M_PI/180.0)*65536.0);}\n')
            target=path/'play'
            subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=undefined',
                '-I',str(path),'-I',str(ROOT/'runtime'),str(ROOT/'runtime/player/play.c'),
                str(ROOT/'runtime/world/collision.c'),
                str(ROOT/'runtime/player/swim.c'),
                str(ROOT/'runtime/player/climb.c'),
                str(ROOT/'tests/host_play.c'),str(path/'sincos.c'),'-lm','-o',str(target)],check=True,capture_output=True,text=True)
            subprocess.run([str(target)],check=True,capture_output=True,text=True)

    @unittest.skipUnless(shutil.which('cc'),'C compiler missing')
    def test_native_bombhei_state_machine(self):
        """The daBmb_c port: notice, fuse, blast, dormancy, grab and throw."""
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)
            (path/'saturn').mkdir()
            (path/'saturn/math3d.h').write_text('#pragma once\n#include <stdint.h>\ntypedef int32_t sat_fx16_t;\ntypedef struct {int32_t x,y,z;} sat_vec3_t;\ntypedef struct {int32_t m[16];} sat_mat4_t;\n')
            (path/'saturn/core.h').write_text('#pragma once\n#include <stdint.h>\n#define SAT_FX16_ONE 65536\ntypedef int sat_result_t;\n#define SAT_OK 0\nuint32_t sat_isqrt32(uint32_t);\n')
            (path/'saturn/math2d.h').write_text('#pragma once\n#include <stdint.h>\ntypedef uint16_t sat_angle16_t;\nsat_angle16_t sat_atan2_16(int32_t y,int32_t x);\nint32_t sat_sin_deg(int32_t);int32_t sat_cos_deg(int32_t);\n')
            (path/'saturn/model3d.h').write_text(
                '#pragma once\n#include <stdint.h>\n#include "saturn/math3d.h"\n'
                'typedef struct {sat_vec3_t position,rotation_deg,scale;} sat_model_transform3d_t;\n'
                'static inline int32_t sat_fx16_mul(int32_t a,int32_t b){return (int32_t)(((int64_t)a*b)>>16);}\n'
                'int32_t sat_sin_deg(int32_t);int32_t sat_cos_deg(int32_t);\n')
            (path/'render').mkdir(exist_ok=True)
            (path/'render/background.h').write_text(
                '#pragma once\n#include <stdint.h>\n#include "saturn/math3d.h"\n#include "saturn/core.h"\n'
                'typedef struct {int d;} sat_model_asset_t,sat_vdp1_texture_t,sat_scene3d_material_t,'
                'sat_projected_vertex_t,sat_scene3d_material_program_t,sm64ds_background_t,'
                'sat_scene3d_material_programs_t,sat_scene3d_instance_binding_t,sat_scene_t;\n')
            (path/'player').mkdir()
            (path/'actors').mkdir()
            shutil.copy(ROOT/'runtime/actors/actor.h',path/'actors/actor.h')
            shutil.copy(ROOT/'runtime/player/player.h',path/'player/player.h')
            shutil.copy(ROOT/'runtime/actors/behaviors/bombhei.c',path/'bombhei.c')
            shutil.copy(ROOT/'tests/host_bombhei.c',path/'host_bombhei.c')
            (path/'host_math.c').write_text(
                '#include <math.h>\n#include <stdint.h>\n'
                'uint32_t sat_isqrt32(uint32_t v){return (uint32_t)sqrt((double)v);}\n'
                'uint16_t sat_atan2_16(int32_t y,int32_t x){double a=atan2((double)y,(double)x);'
                'long v=lround(a/(2*M_PI)*65536.0);return (uint16_t)v;}\n'
                'int32_t sat_sin_deg(int32_t d){return (int32_t)lround(sin(d/65536.0*M_PI/180.0)*65536.0);}\n'
                'int32_t sat_cos_deg(int32_t d){return (int32_t)lround(cos(d/65536.0*M_PI/180.0)*65536.0);}\n'
                'int sat_model_transform3d_identity_stub;\n')
            (path/'host_stubs.c').write_text(
                '#include "actors/actor.h"\n#include <saturn/model3d.h>\n'
                'void sat_model_transform3d_identity(sat_model_transform3d_t*t){t->position=(sat_vec3_t){0,0,0};'
                't->rotation_deg=t->position;t->scale=(sat_vec3_t){65536,65536,65536};}\n'
                'sat_result_t sat_model_transform3d_matrix(const sat_model_transform3d_t*t,sat_mat4_t*m){(void)t;(void)m;return 0;}\n'
                'sat_result_t sm64ds_actor_world_scaled(sm64ds_actor_kind_t*k,uint32_t i,int32_t s){(void)k;(void)i;(void)s;return 0;}\n'
                'void sm64ds_actor_push_away(sm64ds_actor_hit_t*h,int32_t dx,int32_t dz,int32_t d){(void)dx;(void)dz;(void)d;++h->count;if(!h->damage)h->damage=1;}\n'
                'int sm64ds_actor_out_of_range(const sat_vec3_t*p,const sat_vec3_t*f,int32_t r){int32_t dx=p->x-f->x,dz=p->z-f->z;return dx>r||dx<-r||dz>r||dz<-r;}\n'
                'int sm64ds_actor_spawn(sm64ds_actor_kind_t*k,const sat_vec3_t*p,int16_t y){(void)k;(void)p;(void)y;return -1;}\n'
                'void sm64ds_actor_release(sm64ds_actor_kind_t*k,int32_t i){(void)k;(void)i;}\n'
                'sm64ds_actor_kind_t actor_kind_coin;\n')
            target=path/'bombhei'
            subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror','-I',str(path),'-I',str(path/'saturn'),
                str(path/'bombhei.c'),str(ROOT/'runtime/actors/behaviors/actor_math.c'),str(ROOT/'runtime/player/play.c'),
                str(ROOT/'runtime/world/collision.c'),str(ROOT/'runtime/player/swim.c'),
                str(ROOT/'runtime/player/climb.c'),
                str(path/'host_bombhei.c'),
                str(path/'host_math.c'),str(path/'host_stubs.c'),'-lm','-o',str(target)],
                check=True,capture_output=True,text=True)
            out=subprocess.run([str(target)],check=True,capture_output=True,text=True)
            self.assertIn('bombhei ok',out.stdout)

    @unittest.skipUnless(shutil.which('cc'),'C compiler missing')
    def test_native_kuribo_redbombhei_state_machine(self):
        """The daKrb_c/daRedBombhei_c ports: wander, chase hop, stomp,
        side-touch hop, ledge turn, far reset, buddy facing."""
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)
            (path/'saturn').mkdir()
            (path/'saturn/math3d.h').write_text('#pragma once\n#include <stdint.h>\ntypedef struct {int32_t x,y,z;} sat_vec3_t;\ntypedef struct {int32_t m[16];} sat_mat4_t;\n')
            (path/'saturn/core.h').write_text('#pragma once\n#include <stdint.h>\n#define SAT_FX16_ONE 65536\ntypedef int sat_result_t;\n#define SAT_OK 0\nuint32_t sat_isqrt32(uint32_t);\n')
            (path/'saturn/math2d.h').write_text('#pragma once\n#include <stdint.h>\ntypedef uint16_t sat_angle16_t;\nsat_angle16_t sat_atan2_16(int32_t y,int32_t x);\nint32_t sat_sin_deg(int32_t);int32_t sat_cos_deg(int32_t);\n')
            (path/'saturn/model3d.h').write_text(
                '#pragma once\n#include <stdint.h>\n#include "saturn/math3d.h"\n'
                'typedef struct {sat_vec3_t position,rotation_deg,scale;} sat_model_transform3d_t;\n'
                'static inline int32_t sat_fx16_mul(int32_t a,int32_t b){return (int32_t)(((int64_t)a*b)>>16);}\n'
                'int32_t sat_sin_deg(int32_t);int32_t sat_cos_deg(int32_t);\n')
            (path/'render').mkdir(exist_ok=True)
            (path/'render/background.h').write_text(
                '#pragma once\n#include <stdint.h>\n#include "saturn/math3d.h"\n#include "saturn/core.h"\n'
                'typedef struct {int d;} sat_model_asset_t,sat_vdp1_texture_t,sat_scene3d_material_t,'
                'sat_projected_vertex_t,sat_scene3d_material_program_t,sm64ds_background_t,'
                'sat_scene3d_material_programs_t,sat_scene3d_instance_binding_t,sat_scene_t;\n')
            (path/'player').mkdir()
            (path/'actors'/'behaviors').mkdir(parents=True)
            shutil.copy(ROOT/'runtime/actors/actor.h',path/'actors/actor.h')
            shutil.copy(ROOT/'runtime/player/player.h',path/'player/player.h')
            shutil.copy(ROOT/'runtime/actors/behaviors/behaviors.h',path/'actors/behaviors/behaviors.h')
            shutil.copy(ROOT/'runtime/actors/behaviors/kuribo.c',path/'kuribo.c')
            shutil.copy(ROOT/'runtime/actors/behaviors/red_bombhei.c',path/'red_bombhei.c')
            shutil.copy(ROOT/'tests/host_kuribo.c',path/'host_kuribo.c')
            (path/'host_math.c').write_text(
                '#include <math.h>\n#include <stdint.h>\n'
                'uint32_t sat_isqrt32(uint32_t v){return (uint32_t)sqrt((double)v);}\n'
                'uint16_t sat_atan2_16(int32_t y,int32_t x){double a=atan2((double)y,(double)x);'
                'long v=lround(a/(2*M_PI)*65536.0);return (uint16_t)v;}\n'
                'int32_t sat_sin_deg(int32_t d){return (int32_t)lround(sin(d/65536.0*M_PI/180.0)*65536.0);}\n'
                'int32_t sat_cos_deg(int32_t d){return (int32_t)lround(cos(d/65536.0*M_PI/180.0)*65536.0);}\n'
                'int sat_model_transform3d_identity_stub;\n')
            (path/'host_stubs.c').write_text(
                '#include "actors/actor.h"\n#include <saturn/model3d.h>\n'
                'void sat_model_transform3d_identity(sat_model_transform3d_t*t){t->position=(sat_vec3_t){0,0,0};'
                't->rotation_deg=t->position;t->scale=(sat_vec3_t){65536,65536,65536};}\n'
                'sat_result_t sat_model_transform3d_matrix(const sat_model_transform3d_t*t,sat_mat4_t*m){(void)t;(void)m;return 0;}\n'
                'sat_result_t sm64ds_actor_world_scaled(sm64ds_actor_kind_t*k,uint32_t i,int32_t s){(void)k;(void)i;(void)s;return 0;}\n'
                'void sm64ds_actor_push_away(sm64ds_actor_hit_t*h,int32_t dx,int32_t dz,int32_t d){(void)dx;(void)dz;(void)d;++h->count;if(!h->damage)h->damage=1;}\n'
                'int sm64ds_actor_out_of_range(const sat_vec3_t*p,const sat_vec3_t*f,int32_t r){int32_t dx=p->x-f->x,dz=p->z-f->z;return dx>r||dx<-r||dz>r||dz<-r;}\n'
                'sm64ds_actor_kind_t actor_kind_cannon_shutter;\n')
            target=path/'kuribo'
            subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror','-I',str(path),'-I',str(path/'saturn'),'-I',str(ROOT/'runtime'),
                str(path/'kuribo.c'),str(path/'red_bombhei.c'),str(ROOT/'runtime/ui/dialogue.c'),str(ROOT/'runtime/actors/behaviors/actor_math.c'),str(ROOT/'runtime/player/play.c'),
                str(ROOT/'runtime/world/collision.c'),str(ROOT/'runtime/player/swim.c'),
                str(ROOT/'runtime/player/climb.c'),
                str(path/'host_kuribo.c'),
                str(path/'host_math.c'),str(path/'host_stubs.c'),'-lm','-o',str(target)],
                check=True,capture_output=True,text=True)
            out=subprocess.run([str(target)],check=True,capture_output=True,text=True)
            self.assertIn('kuribo ok',out.stdout)

    @unittest.skipUnless(shutil.which('cc'),'C compiler missing')
    def test_native_enemies2_state_machines(self):
        """The daWanwan_c/daIbl_c/daBombking_c ports: chain restraint and
        lunge, slope rolling and spawner respawn, boss activation, front
        grab/carry/throw and behind-grab landing damage."""
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)
            (path/'saturn').mkdir()
            (path/'saturn/math3d.h').write_text('#pragma once\n#include <stdint.h>\ntypedef struct {int32_t x,y,z;} sat_vec3_t;\ntypedef struct {int32_t m[16];} sat_mat4_t;\n')
            (path/'saturn/core.h').write_text('#pragma once\n#include <stdint.h>\n#define SAT_FX16_ONE 65536\ntypedef int sat_result_t;\n#define SAT_OK 0\nuint32_t sat_isqrt32(uint32_t);\n')
            (path/'saturn/math2d.h').write_text('#pragma once\n#include <stdint.h>\ntypedef uint16_t sat_angle16_t;\nsat_angle16_t sat_atan2_16(int32_t y,int32_t x);\nint32_t sat_sin_deg(int32_t);int32_t sat_cos_deg(int32_t);\n')
            (path/'saturn/model3d.h').write_text(
                '#pragma once\n#include <stdint.h>\n#include "saturn/math3d.h"\n'
                'typedef struct {sat_vec3_t position,rotation_deg,scale;} sat_model_transform3d_t;\n'
                'static inline int32_t sat_fx16_mul(int32_t a,int32_t b){return (int32_t)(((int64_t)a*b)>>16);}\n'
                'int32_t sat_sin_deg(int32_t);int32_t sat_cos_deg(int32_t);\n')
            (path/'render').mkdir(exist_ok=True)
            (path/'render/background.h').write_text(
                '#pragma once\n#include <stdint.h>\n#include "saturn/math3d.h"\n#include "saturn/core.h"\n'
                'typedef struct {int d;} sat_model_asset_t,sat_vdp1_texture_t,sat_scene3d_material_t,'
                'sat_projected_vertex_t,sat_scene3d_material_program_t,sm64ds_background_t,'
                'sat_scene3d_material_programs_t,sat_scene3d_instance_binding_t,sat_scene_t;\n')
            (path/'player').mkdir()
            (path/'actors'/'behaviors').mkdir(parents=True)
            shutil.copy(ROOT/'runtime/actors/actor.h',path/'actors/actor.h')
            shutil.copy(ROOT/'runtime/player/player.h',path/'player/player.h')
            shutil.copy(ROOT/'runtime/actors/behaviors/behaviors.h',path/'actors/behaviors/behaviors.h')
            for name in ('wanwan.c','ironball.c','boss.c','pile.c','red_bombhei.c','cannon_shutter.c','cannon.c','waterbomb.c'):
                shutil.copy(ROOT/'runtime/actors/behaviors'/name,path/name)
            shutil.copy(ROOT/'tests/host_enemies2.c',path/'host_enemies2.c')
            (path/'host_math.c').write_text(
                '#include <math.h>\n#include <stdint.h>\n'
                'uint32_t sat_isqrt32(uint32_t v){return (uint32_t)sqrt((double)v);}\n'
                'uint16_t sat_atan2_16(int32_t y,int32_t x){double a=atan2((double)y,(double)x);'
                'long v=lround(a/(2*M_PI)*65536.0);return (uint16_t)v;}\n'
                'int32_t sat_sin_deg(int32_t d){return (int32_t)lround(sin(d/65536.0*M_PI/180.0)*65536.0);}\n'
                'int32_t sat_cos_deg(int32_t d){return (int32_t)lround(cos(d/65536.0*M_PI/180.0)*65536.0);}\n'
                'int sat_model_transform3d_identity_stub;\n')
            (path/'host_stubs.c').write_text(
                '#include "actors/actor.h"\n#include <saturn/model3d.h>\n'
                'void sat_model_transform3d_identity(sat_model_transform3d_t*t){t->position=(sat_vec3_t){0,0,0};'
                't->rotation_deg=t->position;t->scale=(sat_vec3_t){65536,65536,65536};}\n'
                'sat_result_t sat_model_transform3d_matrix(const sat_model_transform3d_t*t,sat_mat4_t*m){(void)t;(void)m;return 0;}\n'
                'sat_result_t sm64ds_actor_world_scaled(sm64ds_actor_kind_t*k,uint32_t i,int32_t s){(void)k;(void)i;(void)s;return 0;}\n')
            target=path/'enemies2'
            subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror','-I',str(path),'-I',str(path/'saturn'),'-I',str(ROOT/'runtime'),
                str(path/'wanwan.c'),str(path/'ironball.c'),str(path/'boss.c'),str(path/'pile.c'),str(path/'red_bombhei.c'),str(path/'cannon_shutter.c'),str(path/'cannon.c'),str(path/'waterbomb.c'),str(ROOT/'runtime/ui/dialogue.c'),
                str(ROOT/'runtime/actors/actor.c'),str(ROOT/'runtime/actors/behaviors/star.c'),
                str(ROOT/'runtime/actors/behaviors/coin.c'),str(ROOT/'runtime/actors/behaviors/bombhei.c'),
                str(ROOT/'runtime/actors/behaviors/actor_math.c'),str(ROOT/'runtime/player/play.c'),
                str(ROOT/'runtime/world/collision.c'),str(ROOT/'runtime/player/swim.c'),
                str(ROOT/'runtime/player/climb.c'),
                str(path/'host_enemies2.c'),
                str(path/'host_math.c'),str(path/'host_stubs.c'),'-lm','-o',str(target)],
                check=True,capture_output=True,text=True)
            out=subprocess.run([str(target)],check=True,capture_output=True,text=True)
            self.assertIn('enemies2 ok',out.stdout)

    @unittest.skipUnless(shutil.which('cc'),'C compiler missing')
    def test_native_sim_boss_grab_throw(self):
        """The stage-simulation grab wiring: a mid-air A edge (not
        consumed as a jump) grabs the king from behind in CHASE and an
        X+jump edge throws him, through stage_simulation_step."""
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)
            (path/'saturn').mkdir()
            (path/'saturn/math3d.h').write_text('#pragma once\n#include <stdint.h>\ntypedef struct {int32_t x,y,z;} sat_vec3_t;\ntypedef struct {int32_t m[16];} sat_mat4_t;\n')
            (path/'saturn/core.h').write_text('#pragma once\n#include <stdint.h>\n#define SAT_FX16_ONE 65536\ntypedef int sat_result_t;\n#define SAT_OK 0\n#define SAT_ERR_INVALID_ARG (-1)\n#define SAT_PANIC_IF_ERROR(x) do{if((x)!=0)__builtin_trap();}while(0)\nuint32_t sat_isqrt32(uint32_t);\n')
            (path/'saturn/math2d.h').write_text('#pragma once\n#include <stdint.h>\ntypedef uint16_t sat_angle16_t;\nsat_angle16_t sat_atan2_16(int32_t y,int32_t x);\nint32_t sat_sin_deg(int32_t);int32_t sat_cos_deg(int32_t);\nstatic inline int32_t sat_fx16_mul(int32_t a,int32_t b){return (int32_t)(((int64_t)a*b)>>16);}\n')
            (path/'saturn/model3d.h').write_text(
                '#pragma once\n#include <stdint.h>\n#include "saturn/math3d.h"\n'
                'typedef struct {sat_vec3_t position,rotation_deg,scale;} sat_model_transform3d_t;\n'
                'int32_t sat_sin_deg(int32_t);int32_t sat_cos_deg(int32_t);\n')
            (path/'saturn/vdp1.h').write_text('#pragma once\n#include <stdint.h>\ntypedef struct {int d;} sat_vdp1_texture_t;\n')
            (path/'saturn/input.h').write_text(
                '#pragma once\n#include <stdint.h>\n'
                '#define SAT_PAD_RIGHT 1\n#define SAT_PAD_LEFT 2\n#define SAT_PAD_A 4\n#define SAT_PAD_B 8\n'
                '#define SAT_PAD_X 16\n#define SAT_PAD_Y 32\n#define SAT_PAD_Z 64\n#define SAT_PAD_C 128\n'
                '#define SAT_PAD_L 256\n#define SAT_PAD_R 512\n#define SAT_PAD_UP 1024\n#define SAT_PAD_DOWN 2048\n'
                '#define SAT_PAD_START 4096\n'
                'typedef struct {uint16_t held, pressed;} sat_pad_state_t;\n')
            (path/'saturn/scene.h').write_text(
                '#pragma once\n#include <stdint.h>\n#include "saturn/math3d.h"\n'
                'typedef struct {sat_vec3_t eye,target;} sat_camera3d_t;\n'
                'typedef struct {int d;} sat_scene_stats_t;\n'
                'void sat_vec3_normalize(const sat_vec3_t*,sat_vec3_t*);\n')
            (path/'render').mkdir(exist_ok=True)
            (path/'render/background.h').write_text(
                '#pragma once\n#include <stdint.h>\n#include "saturn/math3d.h"\n#include "saturn/core.h"\n#include "saturn/vdp1.h"\n'
                'typedef struct {int d;} sat_model_asset_t,sat_scene3d_material_t,'
                'sat_projected_vertex_t,sat_scene3d_material_program_t,sat_scene3d_material_programs_t,'
                'sat_scene3d_instance_binding_t,sat_scene_t,sat_mesh_t,sat_scene3d_instance_t,'
                'sat_aabb3_t,sat_quad3_t,sm64ds_background_t;\n')
            (path/'player').mkdir()
            (path/'actors'/'behaviors').mkdir(parents=True)
            (path/'stage').mkdir()
            (path/'camera').mkdir()
            shutil.copy(ROOT/'runtime/actors/actor.h',path/'actors/actor.h')
            shutil.copy(ROOT/'runtime/actors/system.h',path/'actors/system.h')
            shutil.copy(ROOT/'runtime/player/player.h',path/'player/player.h')
            shutil.copy(ROOT/'runtime/actors/behaviors/behaviors.h',path/'actors/behaviors/behaviors.h')
            shutil.copy(ROOT/'runtime/actors/behaviors/boss.c',path/'boss.c')
            shutil.copy(ROOT/'runtime/stage/simulation.h',path/'stage/simulation.h')
            shutil.copy(ROOT/'runtime/stage/simulation.c',path/'stage/simulation.c')
            shutil.copy(ROOT/'runtime/stage/doors.h',path/'stage/doors.h')
            shutil.copy(ROOT/'tests/host_simgrab.c',path/'host_simgrab.c')
            (path/'stage/descriptor.h').write_text(
                '#pragma once\n#include <stdint.h>\n#include "actors/actor.h"\n'
                'typedef struct {\n'
                ' const sat_vec3_t *pass_door_positions;\n'
                ' const int16_t *pass_door_yaw_degrees;\n'
                ' uint8_t pass_door_count;\n'
                ' struct sm64ds_actor_kind *const *actors;\n'
                ' uint8_t actor_count;\n'
                '} stage_desc_t;\n')
            (path/'camera/controller.h').write_text(
                '#pragma once\n#include <stdint.h>\n#include "player/player.h"\n'
                'typedef struct {int heading_yaw, yaw_view; uint8_t choice;} camera_controller_t;\n'
                'extern const int16_t camera_offsets[8];\n'
                'void camera_controller_follow(camera_controller_t*,const sm64ds_player_t*,int,int);\n')
            (path/'host_math.c').write_text(
                '#include <math.h>\n#include <stdint.h>\n'
                'uint32_t sat_isqrt32(uint32_t v){return (uint32_t)sqrt((double)v);}\n'
                'uint16_t sat_atan2_16(int32_t y,int32_t x){double a=atan2((double)y,(double)x);'
                'long v=lround(a/(2*M_PI)*65536.0);return (uint16_t)v;}\n'
                'int32_t sat_sin_deg(int32_t d){return (int32_t)lround(sin(d/65536.0*M_PI/180.0)*65536.0);}\n'
                'int32_t sat_cos_deg(int32_t d){return (int32_t)lround(cos(d/65536.0*M_PI/180.0)*65536.0);}\n'
                'int sat_model_transform3d_identity_stub;\n')
            (path/'host_stubs.c').write_text(
                '#include "actors/actor.h"\n#include <saturn/model3d.h>\n'
                'void sat_model_transform3d_identity(sat_model_transform3d_t*t){t->position=(sat_vec3_t){0,0,0};'
                't->rotation_deg=t->position;t->scale=(sat_vec3_t){65536,65536,65536};}\n'
                'sat_result_t sat_model_transform3d_matrix(const sat_model_transform3d_t*t,sat_mat4_t*m){(void)t;(void)m;return 0;}\n'
                'sat_result_t sm64ds_actor_world_scaled(sm64ds_actor_kind_t*k,uint32_t i,int32_t s){(void)k;(void)i;(void)s;return 0;}\n'
                'void sat_vec3_normalize(const sat_vec3_t*p,sat_vec3_t*o){(void)p;*o=(sat_vec3_t){0,65536,0};}\n')
            target=path/'simgrab'
            subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror','-I',str(path),'-I',str(path/'saturn'),'-I',str(ROOT/'runtime'),
                str(path/'boss.c'),str(ROOT/'runtime/actors/actor.c'),str(ROOT/'runtime/actors/system.c'),
                str(ROOT/'runtime/actors/behaviors/star.c'),str(ROOT/'runtime/actors/behaviors/coin.c'),str(ROOT/'runtime/actors/behaviors/bombhei.c'),
                str(ROOT/'runtime/actors/behaviors/actor_math.c'),str(ROOT/'runtime/ui/dialogue.c'),str(ROOT/'runtime/player/play.c'),
                str(ROOT/'runtime/world/collision.c'),str(ROOT/'runtime/player/swim.c'),
                str(ROOT/'runtime/player/climb.c'),str(path/'stage/simulation.c'),
                str(path/'host_simgrab.c'),
                str(path/'host_math.c'),str(path/'host_stubs.c'),'-lm','-o',str(target)],
                check=True,capture_output=True,text=True)
            out=subprocess.run([str(target)],check=True,capture_output=True,text=True)
            self.assertIn('simgrab ok',out.stdout)

    @unittest.skipUnless(os.getenv('SM64DS_ROM'),'local ROM absent')
    def test_castle_kcl_render_scale_alignment(self):
        from sm64ds_pipeline.filesystem import Filesystem
        from sm64ds_pipeline.bmd import convert_bmd
        fs=Filesystem.from_file(Path(os.environ['SM64DS_ROM']))
        prisms=decode_kcl(fs.read('data/stage/main_castle/main_castle.kcl'))
        self.assertEqual(len(prisms),1243)
        model=convert_bmd(fs.read('data/stage/main_castle/main_castle_all.bmd'))
        vertices=[tuple(c*128/4096 for c in (v.x,v.y,v.z)) for v in model.vertices]
        # Reconstructed KCL corners match BMD corners closely despite
        # separately quantized normals and invisible collision-only walls.
        distances=sorted(min(sum((a-b)**2 for a,b in zip(point,v)) for v in vertices)**.5
                         for p in prisms for point in p.vertices)
        self.assertLess(distances[len(distances)//2],0.04)

    @unittest.skipUnless(os.getenv('SM64DS_ROM'),'local ROM absent')
    def test_gameplay_head_matches_body_attachment_space(self):
        from sm64ds_pipeline.filesystem import Filesystem, Narc
        from sm64ds_pipeline.bmd import convert_bmd
        from sm64ds_pipeline.skybox import emit_skybox
        fs=Filesystem.from_file(Path(os.environ['SM64DS_ROM']))
        arc=Narc(fs.read('ARCHIVE/arc0.narc'))
        self.assertEqual(arc.names[129],'data/player/mario_head_cap.bmd')
        head=convert_bmd(fs.read('ARCHIVE/arc0.narc:129'))
        _,_,report=emit_skybox(head,'mario_head',palette_base=4)
        self.assertEqual(head.scale_shift,0)
        self.assertEqual(report['scale_divisor'],1)
        self.assertEqual(report['faces_without_texture'],0)
        self.assertEqual(report['native_quad_commands'],206)

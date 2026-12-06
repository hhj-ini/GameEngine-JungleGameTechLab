# 적 팀 타워에 쓰는 SF 메시 7종과 공용 재질 7종을 절차적으로 만들어 Content/Meshes/SciFi 아래에 씁니다.
# 각 메시는 바꿔 끼우는 아군 메시와 같은 크기(발판 폭·높이)를 1단계 배율 기준으로 맞춥니다.
# 그래서 타워 코드의 GetPieceScale을 그대로 쓰고, 레이저탑은 빔이 나가는 렌즈를 판다 눈과 같은 자리에 둡니다.
#
# 사용법: powershell -ExecutionPolicy Bypass -File Games/TowerDefense/Tools/generate_scifi_towers.ps1
$ErrorActionPreference = 'Stop'

$Source = @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
using System.Text;

public struct V3 {
    public float X, Y, Z;
    public V3(float x, float y, float z) { X = x; Y = y; Z = z; }
    public static V3 operator +(V3 a, V3 b) { return new V3(a.X + b.X, a.Y + b.Y, a.Z + b.Z); }
    public static V3 operator -(V3 a, V3 b) { return new V3(a.X - b.X, a.Y - b.Y, a.Z - b.Z); }
    public static V3 operator *(V3 a, float s) { return new V3(a.X * s, a.Y * s, a.Z * s); }
    public static V3 operator -(V3 a) { return new V3(-a.X, -a.Y, -a.Z); }
    public static float Dot(V3 a, V3 b) { return a.X * b.X + a.Y * b.Y + a.Z * b.Z; }
    public static V3 Cross(V3 a, V3 b) { return new V3(a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X); }
    public float Length() { return (float)Math.Sqrt(Dot(this, this)); }
    public V3 Normalized() { float l = Length(); return l > 1e-8f ? this * (1.0f / l) : new V3(0, 0, 1); }
}

public static class Mat {
    public const int Hull = 0, Panel = 1, Cyan = 2, Green = 3, Purple = 4, Amber = 5, Red = 6;
    public static readonly string[] Names = { "Hull", "Panel", "Cyan", "Green", "Purple", "Amber", "Red" };
}

public class SciFiMesh {
    readonly List<V3>[] mPositions = new List<V3>[Mat.Names.Length];
    readonly List<V3>[] mNormals = new List<V3>[Mat.Names.Length];

    public SciFiMesh() {
        for (int i = 0; i < Mat.Names.Length; ++i) { mPositions[i] = new List<V3>(); mNormals[i] = new List<V3>(); }
    }

    static float Rad(float degrees) { return degrees * (float)Math.PI / 180.0f; }

    // 면 법선이 Outward 쪽을 보도록 감는 순서를 맞춥니다. 엔진 메시는 (b-a)x(c-a)가 바깥 법선입니다.
    public void Tri(int m, V3 a, V3 b, V3 c, V3 outward) {
        V3 n = V3.Cross(b - a, c - a);
        if (n.Length() < 1e-9f) return;
        if (V3.Dot(n, outward) < 0) { V3 t = b; b = c; c = t; n = -n; }
        n = n.Normalized();
        mPositions[m].Add(a); mPositions[m].Add(b); mPositions[m].Add(c);
        mNormals[m].Add(n); mNormals[m].Add(n); mNormals[m].Add(n);
    }

    public void Quad(int m, V3 a, V3 b, V3 c, V3 d, V3 outward) {
        Tri(m, a, b, c, outward);
        Tri(m, a, c, d, outward);
    }

    static V3 RingPoint(float cx, float cy, float z, float r, float angle) {
        return new V3(cx + r * (float)Math.Cos(angle), cy + r * (float)Math.Sin(angle), z);
    }

    // 세로축 각기둥(또는 원뿔대)입니다. Phase는 첫 꼭짓점 각도(도)입니다.
    public void Prism(int m, float cx, float cy, float z0, float z1, float r0, float r1, int sides, float phase) {
        for (int i = 0; i < sides; ++i) {
            float a0 = Rad(phase) + 2.0f * (float)Math.PI * i / sides;
            float a1 = Rad(phase) + 2.0f * (float)Math.PI * (i + 1) / sides;
            V3 b0 = RingPoint(cx, cy, z0, r0, a0), b1 = RingPoint(cx, cy, z0, r0, a1);
            V3 t0 = RingPoint(cx, cy, z1, r1, a0), t1 = RingPoint(cx, cy, z1, r1, a1);
            V3 mid = (b0 + b1 + t0 + t1) * 0.25f;
            V3 radial = new V3(mid.X - cx, mid.Y - cy, 0);
            Quad(m, b0, b1, t1, t0, radial);
            if (r1 > 0) Tri(m, new V3(cx, cy, z1), t0, t1, new V3(0, 0, 1));
            if (r0 > 0) Tri(m, new V3(cx, cy, z0), b0, b1, new V3(0, 0, -1));
        }
    }

    // 속이 빈 고리(와셔)입니다.
    public void Ring(int m, float cx, float cy, float z0, float z1, float rin, float rout, int sides, float phase) {
        for (int i = 0; i < sides; ++i) {
            float a0 = Rad(phase) + 2.0f * (float)Math.PI * i / sides;
            float a1 = Rad(phase) + 2.0f * (float)Math.PI * (i + 1) / sides;
            V3 ob0 = RingPoint(cx, cy, z0, rout, a0), ob1 = RingPoint(cx, cy, z0, rout, a1);
            V3 ot0 = RingPoint(cx, cy, z1, rout, a0), ot1 = RingPoint(cx, cy, z1, rout, a1);
            V3 ib0 = RingPoint(cx, cy, z0, rin, a0), ib1 = RingPoint(cx, cy, z0, rin, a1);
            V3 it0 = RingPoint(cx, cy, z1, rin, a0), it1 = RingPoint(cx, cy, z1, rin, a1);
            float am = (a0 + a1) * 0.5f;
            V3 radial = new V3((float)Math.Cos(am), (float)Math.Sin(am), 0);
            Quad(m, ob0, ob1, ot1, ot0, radial);
            Quad(m, ib0, ib1, it1, it0, -radial);
            Quad(m, it0, it1, ot1, ot0, new V3(0, 0, 1));
            Quad(m, ib0, ib1, ob1, ob0, new V3(0, 0, -1));
        }
    }

    // 중심과 크기로 정한 상자를 Z축으로 Yaw(도)만큼 돌립니다.
    public void Box(int m, float cx, float cy, float cz, float sx, float sy, float sz, float yaw) {
        float c = (float)Math.Cos(Rad(yaw)), s = (float)Math.Sin(Rad(yaw));
        V3 center = new V3(cx, cy, cz);
        V3[] p = new V3[8];
        for (int i = 0; i < 8; ++i) {
            float lx = ((i & 1) != 0 ? 0.5f : -0.5f) * sx;
            float ly = ((i & 2) != 0 ? 0.5f : -0.5f) * sy;
            float lz = ((i & 4) != 0 ? 0.5f : -0.5f) * sz;
            p[i] = new V3(cx + lx * c - ly * s, cy + lx * s + ly * c, cz + lz);
        }
        int[][] faces = {
            new[] { 0, 2, 6, 4 }, new[] { 1, 3, 7, 5 },
            new[] { 0, 1, 5, 4 }, new[] { 2, 3, 7, 6 },
            new[] { 0, 1, 3, 2 }, new[] { 4, 5, 7, 6 },
        };
        foreach (int[] f in faces) {
            V3 mid = (p[f[0]] + p[f[1]] + p[f[2]] + p[f[3]]) * 0.25f;
            Quad(m, p[f[0]], p[f[1]], p[f[2]], p[f[3]], mid - center);
        }
    }

    // 두 점을 잇는 원기둥입니다.
    public void Cylinder(int m, V3 p0, V3 p1, float r, int sides) {
        V3 axis = (p1 - p0).Normalized();
        V3 helper = Math.Abs(axis.Z) < 0.9f ? new V3(0, 0, 1) : new V3(1, 0, 0);
        V3 u = V3.Cross(axis, helper).Normalized();
        V3 v = V3.Cross(axis, u).Normalized();
        for (int i = 0; i < sides; ++i) {
            float a0 = 2.0f * (float)Math.PI * i / sides, a1 = 2.0f * (float)Math.PI * (i + 1) / sides;
            V3 d0 = u * (float)Math.Cos(a0) + v * (float)Math.Sin(a0);
            V3 d1 = u * (float)Math.Cos(a1) + v * (float)Math.Sin(a1);
            Quad(m, p0 + d0 * r, p0 + d1 * r, p1 + d1 * r, p1 + d0 * r, d0 + d1);
            Tri(m, p1, p1 + d0 * r, p1 + d1 * r, axis);
            Tri(m, p0, p0 + d0 * r, p0 + d1 * r, -axis);
        }
    }

    public void Sphere(int m, V3 c, float r, int segments, int rings) {
        for (int j = 0; j < rings; ++j) {
            float t0 = (float)Math.PI * j / rings - (float)Math.PI * 0.5f;
            float t1 = (float)Math.PI * (j + 1) / rings - (float)Math.PI * 0.5f;
            for (int i = 0; i < segments; ++i) {
                float a0 = 2.0f * (float)Math.PI * i / segments, a1 = 2.0f * (float)Math.PI * (i + 1) / segments;
                V3 p00 = c + Dir(a0, t0) * r, p10 = c + Dir(a1, t0) * r;
                V3 p01 = c + Dir(a0, t1) * r, p11 = c + Dir(a1, t1) * r;
                V3 mid = (p00 + p10 + p01 + p11) * 0.25f - c;
                if (j > 0) Tri(m, p00, p10, p11, mid);
                if (j < rings - 1) Tri(m, p00, p11, p01, mid);
            }
        }
    }

    static V3 Dir(float azimuth, float elevation) {
        return new V3((float)(Math.Cos(elevation) * Math.Cos(azimuth)), (float)(Math.Cos(elevation) * Math.Sin(azimuth)), (float)Math.Sin(elevation));
    }

    // 위아래로 뾰족한 팔면체(수정 결정)입니다.
    public void Crystal(int m, V3 c, float r, float h) {
        V3 top = c + new V3(0, 0, h), bottom = c - new V3(0, 0, h);
        for (int i = 0; i < 4; ++i) {
            float a0 = (float)Math.PI * 0.5f * i, a1 = (float)Math.PI * 0.5f * (i + 1);
            V3 e0 = c + new V3((float)Math.Cos(a0) * r, (float)Math.Sin(a0) * r, 0);
            V3 e1 = c + new V3((float)Math.Cos(a1) * r, (float)Math.Sin(a1) * r, 0);
            Tri(m, e0, e1, top, (e0 + e1 + top) * (1.0f / 3.0f) - c);
            Tri(m, e0, e1, bottom, (e0 + e1 + bottom) * (1.0f / 3.0f) - c);
        }
    }

    // 1단계 배율(Unit)로 나눠 엔진 메시 좌표로 바꾼 뒤 정적 메시 에셋으로 씁니다.
    public void Save(string path, string guidSeed, string materialFolder, float unit) {
        List<V3> positions = new List<V3>(), normals = new List<V3>();
        List<int[]> sections = new List<int[]>();
        List<int> slots = new List<int>();
        for (int m = 0; m < Mat.Names.Length; ++m) {
            if (mPositions[m].Count == 0) continue;
            sections.Add(new[] { positions.Count, mPositions[m].Count, slots.Count });
            slots.Add(m);
            foreach (V3 p in mPositions[m]) positions.Add(p * (1.0f / unit));
            normals.AddRange(mNormals[m]);
        }

        MemoryStream payload = new MemoryStream();
        BinaryWriter w = new BinaryWriter(payload);
        w.Write((uint)positions.Count); foreach (V3 p in positions) { w.Write(p.X); w.Write(p.Y); w.Write(p.Z); }
        w.Write((uint)normals.Count); foreach (V3 n in normals) { w.Write(n.X); w.Write(n.Y); w.Write(n.Z); }
        w.Write((uint)0); // 탄젠트
        w.Write((uint)0); // 정점 색
        w.Write((uint)0); // UV 채널
        w.Write((uint)positions.Count); for (int i = 0; i < positions.Count; ++i) w.Write((uint)i);
        w.Write((uint)1); // 섹션 버전
        w.Write((uint)slots.Count);
        foreach (int m in slots) {
            WriteString(w, "SciFi_" + Mat.Names[m]);
            WriteString(w, materialFolder + "/M_SciFi_" + Mat.Names[m] + ".masset");
        }
        w.Write((uint)sections.Count);
        foreach (int[] s in sections) { w.Write((uint)s[0]); w.Write((uint)s[1]); w.Write((uint)s[2]); }
        // 충돌 버전 2: 볼록·구·상자·캡슐 모두 비우면 메시 경계 상자를 씁니다.
        w.Write((uint)2); w.Write((uint)0); w.Write((uint)0); w.Write((uint)0); w.Write((uint)0);
        w.Flush();
        WriteAsset(path, 2, payload.ToArray(), guidSeed);
    }

    public static void WriteString(BinaryWriter w, string value) {
        byte[] bytes = Encoding.UTF8.GetBytes(value);
        w.Write((uint)bytes.Length);
        w.Write(bytes);
    }

    // MACAWAST 버전 3 헤더: 매직, 버전, 종류, 본문 길이, GUID, 썸네일 길이입니다. GUID는 이름에서 정해 다시 만들어도 같습니다.
    public static void WriteAsset(string path, uint type, byte[] payload, string guidSeed) {
        byte[] guid;
        using (MD5 md5 = MD5.Create()) guid = md5.ComputeHash(Encoding.UTF8.GetBytes("SciFiTower:" + guidSeed));
        Directory.CreateDirectory(Path.GetDirectoryName(path));
        using (BinaryWriter w = new BinaryWriter(File.Create(path))) {
            w.Write(Encoding.ASCII.GetBytes("MACAWAST"));
            w.Write((uint)3);
            w.Write(type);
            w.Write((ulong)payload.Length);
            w.Write(guid);
            w.Write((uint)0);
            w.Write(payload);
        }
    }

    // 기본 셰이더를 쓰는 재질(버전 4) 하나를 씁니다.
    public static void SaveMaterial(string path, string name, float[] baseColor, float specular, float shininess, float[] emissive) {
        MemoryStream payload = new MemoryStream();
        BinaryWriter w = new BinaryWriter(payload);
        w.Write((uint)4);
        WriteString(w, name);
        WriteString(w, "6D414341-5753-4844-8000-000000000001");
        foreach (float f in baseColor) w.Write(f);
        WriteString(w, ""); WriteString(w, "");
        w.Write(specular); w.Write(shininess); w.Write(1.0f);
        w.Write((byte)0); // 양면 아님
        foreach (float f in new[] { 1f, 1f, 1f, 1f }) w.Write(f); // 반사광 색
        foreach (float f in new[] { 1f, 1f, 1f, 1f }) w.Write(f); // 환경광 색
        foreach (float f in emissive) w.Write(f);
        foreach (float f in new[] { 1f, 1f, 1f, 1f }) w.Write(f); // 반사 색
        w.Write(0.0f);
        WriteString(w, ""); WriteString(w, ""); WriteString(w, "");
        w.Write((uint)0); // 불투명
        w.Flush();
        WriteAsset(path, 4, payload.ToArray(), "Material:" + name);
    }
}

public static class SciFiTowers {
    static V3 P(float x, float y, float z) { return new V3(x, y, z); }

    // 아래 치수는 모두 1단계에서 보이는 실제 크기(m)입니다. Z가 위, 원점이 발밑 가운데입니다.

    // 경비탑: 육각 받침 위 쌍포 포탑. 기즈모(폭 2.26m, 높이 2.24m)를 대신합니다.
    public static SciFiMesh Guard() {
        SciFiMesh m = new SciFiMesh();
        m.Prism(Mat.Hull, 0, 0, 0.0f, 0.25f, 1.12f, 1.0f, 6, 30);
        m.Ring(Mat.Cyan, 0, 0, 0.25f, 0.31f, 0.86f, 0.99f, 6, 30);
        m.Prism(Mat.Panel, 0, 0, 0.25f, 0.42f, 0.85f, 0.74f, 6, 30);
        m.Prism(Mat.Hull, 0, 0, 0.42f, 1.25f, 0.42f, 0.36f, 8, 22.5f);
        for (int i = 0; i < 4; ++i) {
            float a = 45 + 90 * i, r = 0.4f;
            m.Box(Mat.Cyan, r * (float)Math.Cos(a * Math.PI / 180), r * (float)Math.Sin(a * Math.PI / 180), 0.85f, 0.04f, 0.07f, 0.6f, a);
        }
        m.Box(Mat.Hull, 0, 0.05f, 1.5f, 1.0f, 1.1f, 0.5f, 0);
        m.Box(Mat.Panel, 0, -0.05f, 1.82f, 0.8f, 0.8f, 0.14f, 0);
        m.Box(Mat.Panel, 0.53f, 0.05f, 1.5f, 0.08f, 0.9f, 0.34f, 0);
        m.Box(Mat.Panel, -0.53f, 0.05f, 1.5f, 0.08f, 0.9f, 0.34f, 0);
        m.Box(Mat.Cyan, 0, 0.61f, 1.6f, 0.5f, 0.04f, 0.1f, 0);
        foreach (float x in new[] { -0.25f, 0.25f }) {
            m.Cylinder(Mat.Panel, P(x, 0.55f, 1.42f), P(x, 1.08f, 1.42f), 0.08f, 10);
            m.Cylinder(Mat.Hull, P(x, 0.75f, 1.42f), P(x, 0.85f, 1.42f), 0.105f, 10);
            m.Cylinder(Mat.Cyan, P(x, 1.08f, 1.42f), P(x, 1.12f, 1.42f), 0.06f, 10);
        }
        m.Cylinder(Mat.Panel, P(0.3f, -0.3f, 1.89f), P(0.3f, -0.3f, 2.17f), 0.025f, 6);
        m.Sphere(Mat.Red, P(0.3f, -0.3f, 2.2f), 0.05f, 8, 5);
        return m;
    }

    // 치유탑: 떠 있는 초록 고리 두 개와 꼭대기 치유 구슬. 컵(폭 1.28m, 높이 3.04m)을 대신합니다.
    public static SciFiMesh Healing() {
        SciFiMesh m = new SciFiMesh();
        m.Prism(Mat.Hull, 0, 0, 0.0f, 0.3f, 0.64f, 0.55f, 6, 30);
        m.Ring(Mat.Green, 0, 0, 0.3f, 0.35f, 0.45f, 0.55f, 6, 30);
        m.Prism(Mat.Panel, 0, 0, 0.3f, 0.5f, 0.45f, 0.36f, 6, 30);
        m.Prism(Mat.Hull, 0, 0, 0.5f, 2.3f, 0.2f, 0.15f, 8, 22.5f);
        m.Box(Mat.Green, 0, 0.2f, 0.95f, 0.2f, 0.03f, 0.06f, 0);
        m.Box(Mat.Green, 0, 0.2f, 0.95f, 0.06f, 0.03f, 0.2f, 0);
        m.Ring(Mat.Green, 0, 0, 1.25f, 1.31f, 0.36f, 0.47f, 20, 0);
        m.Ring(Mat.Green, 0, 0, 1.75f, 1.81f, 0.3f, 0.4f, 20, 0);
        for (int i = 0; i < 3; ++i) {
            float a = 90 + 120 * i;
            m.Box(Mat.Panel, 0.3f * (float)Math.Cos(a * Math.PI / 180), 0.3f * (float)Math.Sin(a * Math.PI / 180), 1.53f, 0.24f, 0.04f, 0.04f, a);
        }
        m.Prism(Mat.Panel, 0, 0, 2.3f, 2.42f, 0.22f, 0.26f, 8, 22.5f);
        for (int i = 0; i < 4; ++i) {
            float a = 45 + 90 * i;
            m.Box(Mat.Panel, 0.21f * (float)Math.Cos(a * Math.PI / 180), 0.21f * (float)Math.Sin(a * Math.PI / 180), 2.62f, 0.05f, 0.05f, 0.4f, a);
        }
        m.Sphere(Mat.Green, P(0, 0, 2.74f), 0.22f, 14, 8);
        return m;
    }

    // 레이저탑: 앞(+Y)을 보는 쌍렌즈 포대. 판다(폭 1.76m, 높이 2.36m)를 대신합니다.
    // 렌즈 앞면 가운데는 판다 눈 자리(±0.113, 0.31, 0.808) x 2.2 = (±0.249, 0.682, 1.778)입니다.
    public static SciFiMesh Laser() {
        SciFiMesh m = new SciFiMesh();
        m.Prism(Mat.Hull, 0, 0, 0.0f, 0.22f, 0.86f, 0.78f, 8, 22.5f);
        m.Ring(Mat.Cyan, 0, 0, 0.22f, 0.27f, 0.63f, 0.74f, 8, 22.5f);
        m.Prism(Mat.Panel, 0, 0, 0.22f, 0.45f, 0.62f, 0.5f, 8, 22.5f);
        m.Prism(Mat.Hull, 0, 0, 0.45f, 1.5f, 0.26f, 0.22f, 8, 22.5f);
        m.Box(Mat.Hull, 0, 0.12f, 1.78f, 0.86f, 0.76f, 0.6f, 0);
        m.Box(Mat.Panel, 0, 0.05f, 2.14f, 0.62f, 0.56f, 0.12f, 0);
        m.Box(Mat.Panel, 0.48f, 0.05f, 1.78f, 0.1f, 0.6f, 0.42f, 0);
        m.Box(Mat.Panel, -0.48f, 0.05f, 1.78f, 0.1f, 0.6f, 0.42f, 0);
        foreach (float x in new[] { -0.249f, 0.249f }) {
            m.Cylinder(Mat.Panel, P(x, 0.5f, 1.778f), P(x, 0.64f, 1.778f), 0.12f, 14);
            m.Cylinder(Mat.Cyan, P(x, 0.64f, 1.778f), P(x, 0.682f, 1.778f), 0.09f, 14);
        }
        m.Box(Mat.Red, 0, 0.505f, 2.0f, 0.2f, 0.02f, 0.05f, 0);
        m.Box(Mat.Cyan, 0, -0.265f, 1.7f, 0.5f, 0.02f, 0.05f, 0);
        m.Box(Mat.Cyan, 0, -0.265f, 1.86f, 0.5f, 0.02f, 0.05f, 0);
        m.Cylinder(Mat.Panel, P(-0.2f, -0.1f, 2.2f), P(-0.2f, -0.1f, 2.36f), 0.02f, 6);
        return m;
    }

    // 장판탑: 보라 에너지 웅덩이를 둘러싼 낮은 방출기. 냄비(폭 1.8m, 높이 0.57m)를 대신합니다.
    public static SciFiMesh Pool() {
        SciFiMesh m = new SciFiMesh();
        m.Prism(Mat.Hull, 0, 0, 0.0f, 0.16f, 0.9f, 0.85f, 8, 22.5f);
        m.Ring(Mat.Panel, 0, 0, 0.16f, 0.24f, 0.62f, 0.82f, 8, 22.5f);
        m.Prism(Mat.Purple, 0, 0, 0.16f, 0.2f, 0.62f, 0.62f, 24, 0);
        for (int i = 0; i < 4; ++i) {
            float a = 45 + 90 * i, r = 0.72f;
            float x = r * (float)Math.Cos(a * Math.PI / 180), y = r * (float)Math.Sin(a * Math.PI / 180);
            m.Box(Mat.Hull, x, y, 0.37f, 0.15f, 0.15f, 0.34f, a);
            m.Box(Mat.Purple, x, y, 0.56f, 0.11f, 0.11f, 0.04f, a);
        }
        m.Prism(Mat.Panel, 0, 0, 0.2f, 0.4f, 0.16f, 0.08f, 8, 22.5f);
        m.Sphere(Mat.Purple, P(0, 0, 0.47f), 0.08f, 10, 6);
        return m;
    }

    // 몸빵탑: 앞(+Y)에 장갑판을 겹친 방벽. 책(폭 1.7m, 두께 0.5m, 높이 2.1m)을 대신합니다. 탑 코드가 90도 돌려 앞면이 카메라를 봅니다.
    public static SciFiMesh Tank() {
        SciFiMesh m = new SciFiMesh();
        m.Box(Mat.Hull, 0, 0, 0.1f, 1.7f, 0.6f, 0.2f, 0);
        m.Box(Mat.Hull, 0, -0.02f, 1.05f, 1.5f, 0.42f, 1.7f, 0);
        foreach (float z in new[] { 0.55f, 1.05f, 1.55f }) m.Box(Mat.Panel, 0, 0.21f, z, 1.3f, 0.06f, 0.42f, 0);
        foreach (float z in new[] { 0.8f, 1.3f }) m.Box(Mat.Cyan, 0, 0.23f, z, 1.1f, 0.03f, 0.05f, 0);
        foreach (float x in new[] { -0.8f, 0.8f }) {
            m.Box(Mat.Panel, x, 0, 0.95f, 0.16f, 0.52f, 1.5f, 0);
            m.Box(Mat.Red, x, 0.265f, 1.5f, 0.08f, 0.02f, 0.08f, 0);
        }
        m.Box(Mat.Hull, 0, 0, 1.97f, 1.6f, 0.46f, 0.14f, 0);
        foreach (float x in new[] { -0.55f, 0f, 0.55f }) m.Box(Mat.Panel, x, 0, 2.1f, 0.3f, 0.4f, 0.14f, 0);
        m.Box(Mat.Cyan, 0, -0.24f, 1.05f, 0.8f, 0.02f, 0.06f, 0);
        return m;
    }

    // 버프탑: 호박색 고리를 감은 첨탑. 음료(폭 1.5m, 높이 3.0m)를 대신합니다.
    public static SciFiMesh Buff() {
        SciFiMesh m = new SciFiMesh();
        m.Prism(Mat.Hull, 0, 0, 0.0f, 0.3f, 0.72f, 0.62f, 6, 30);
        m.Ring(Mat.Amber, 0, 0, 0.3f, 0.35f, 0.5f, 0.62f, 6, 30);
        m.Prism(Mat.Panel, 0, 0, 0.3f, 0.55f, 0.5f, 0.4f, 6, 30);
        m.Prism(Mat.Hull, 0, 0, 0.55f, 2.45f, 0.26f, 0.1f, 6, 30);
        for (int i = 0; i < 3; ++i) {
            float a = 90 + 120 * i;
            m.Box(Mat.Panel, 0.36f * (float)Math.Cos(a * Math.PI / 180), 0.36f * (float)Math.Sin(a * Math.PI / 180), 1.15f, 0.34f, 0.06f, 1.2f, a);
        }
        m.Ring(Mat.Amber, 0, 0, 0.92f, 0.98f, 0.36f, 0.45f, 18, 0);
        m.Ring(Mat.Amber, 0, 0, 1.5f, 1.56f, 0.28f, 0.36f, 18, 0);
        m.Ring(Mat.Amber, 0, 0, 2.08f, 2.14f, 0.2f, 0.27f, 18, 0);
        m.Crystal(Mat.Amber, P(0, 0, 2.72f), 0.17f, 0.28f);
        return m;
    }

    // 벌레탑: 측면 발진구가 빛나는 격납고와 레이더 접시, 갑판의 소형 드론 셋. 성 조각 탑(폭 1.76m, 1단계 높이 2.24m)을 대신합니다.
    public static SciFiMesh Drone() {
        SciFiMesh m = new SciFiMesh();
        m.Prism(Mat.Hull, 0, 0, 0.0f, 0.55f, 0.88f, 0.8f, 8, 22.5f);
        for (int i = 0; i < 4; ++i) {
            float a = 90 * i, r = 0.79f;
            m.Box(Mat.Cyan, r * (float)Math.Cos(a * Math.PI / 180), r * (float)Math.Sin(a * Math.PI / 180), 0.26f, 0.03f, 0.36f, 0.22f, a);
        }
        m.Prism(Mat.Panel, 0, 0, 0.55f, 0.65f, 0.83f, 0.83f, 8, 22.5f);
        m.Ring(Mat.Cyan, 0, 0, 0.65f, 0.69f, 0.71f, 0.8f, 8, 22.5f);
        m.Prism(Mat.Hull, 0, 0, 0.65f, 1.45f, 0.5f, 0.42f, 8, 22.5f);
        m.Box(Mat.Red, 0, 0.47f, 1.2f, 0.18f, 0.03f, 0.05f, 0);
        for (int i = 0; i < 3; ++i) {
            float a = 30 + 120 * i, r = 0.68f;
            float x = r * (float)Math.Cos(a * Math.PI / 180), y = r * (float)Math.Sin(a * Math.PI / 180);
            m.Box(Mat.Hull, x, y, 0.72f, 0.2f, 0.2f, 0.09f, a);
            m.Box(Mat.Red, x, y, 0.775f, 0.09f, 0.09f, 0.025f, a);
            m.Box(Mat.Panel, x, y, 0.78f, 0.34f, 0.03f, 0.02f, a + 45);
            m.Box(Mat.Panel, x, y, 0.78f, 0.34f, 0.03f, 0.02f, a - 45);
        }
        m.Cylinder(Mat.Panel, P(0, 0, 1.45f), P(0, 0, 1.9f), 0.06f, 8);
        m.Prism(Mat.Panel, 0, 0, 1.9f, 2.08f, 0.1f, 0.45f, 12, 0);
        m.Prism(Mat.Cyan, 0, 0, 2.08f, 2.1f, 0.38f, 0.38f, 12, 0);
        m.Cylinder(Mat.Panel, P(0, 0, 2.1f), P(0, 0, 2.22f), 0.02f, 6);
        m.Sphere(Mat.Red, P(0, 0, 2.26f), 0.05f, 8, 5);
        return m;
    }

    public static void Generate(string content) {
        string meshFolder = Path.Combine(content, "Meshes", "SciFi");
        string materialFolder = "Meshes/SciFi/Materials";
        string materialDisk = Path.Combine(meshFolder, "Materials");

        SciFiMesh.SaveMaterial(Path.Combine(materialDisk, "M_SciFi_Hull.masset"), "M_SciFi_Hull", new[] { 0.035f, 0.04f, 0.055f, 1f }, 0.25f, 24f, new[] { 0f, 0f, 0f, 1f });
        SciFiMesh.SaveMaterial(Path.Combine(materialDisk, "M_SciFi_Panel.masset"), "M_SciFi_Panel", new[] { 0.22f, 0.25f, 0.3f, 1f }, 0.45f, 48f, new[] { 0f, 0f, 0f, 1f });
        SciFiMesh.SaveMaterial(Path.Combine(materialDisk, "M_SciFi_Cyan.masset"), "M_SciFi_Cyan", new[] { 0.15f, 0.85f, 1.0f, 1f }, 0.3f, 32f, new[] { 0.25f, 1.6f, 2.0f, 1f });
        SciFiMesh.SaveMaterial(Path.Combine(materialDisk, "M_SciFi_Green.masset"), "M_SciFi_Green", new[] { 0.3f, 1.0f, 0.5f, 1f }, 0.3f, 32f, new[] { 0.4f, 1.8f, 0.7f, 1f });
        SciFiMesh.SaveMaterial(Path.Combine(materialDisk, "M_SciFi_Purple.masset"), "M_SciFi_Purple", new[] { 0.7f, 0.3f, 1.0f, 1f }, 0.3f, 32f, new[] { 1.2f, 0.4f, 1.9f, 1f });
        SciFiMesh.SaveMaterial(Path.Combine(materialDisk, "M_SciFi_Amber.masset"), "M_SciFi_Amber", new[] { 1.0f, 0.6f, 0.15f, 1f }, 0.3f, 32f, new[] { 2.0f, 1.1f, 0.25f, 1f });
        SciFiMesh.SaveMaterial(Path.Combine(materialDisk, "M_SciFi_Red.masset"), "M_SciFi_Red", new[] { 1.0f, 0.15f, 0.12f, 1f }, 0.3f, 32f, new[] { 2.0f, 0.25f, 0.18f, 1f });

        // 두 번째 값은 그 타워의 1단계 GetPieceScale(엔진 메시 좌표 1이 몇 m인지)입니다.
        Guard().Save(Path.Combine(meshFolder, "SM_SciFi_Guard.masset"), "Guard", materialFolder, 2.0f);
        Healing().Save(Path.Combine(meshFolder, "SM_SciFi_Healing.masset"), "Healing", materialFolder, 12.5f);
        Laser().Save(Path.Combine(meshFolder, "SM_SciFi_Laser.masset"), "Laser", materialFolder, 2.2f);
        Pool().Save(Path.Combine(meshFolder, "SM_SciFi_Pool.masset"), "Pool", materialFolder, 6.0f);
        Tank().Save(Path.Combine(meshFolder, "SM_SciFi_Tank.masset"), "Tank", materialFolder, 9.0f);
        Buff().Save(Path.Combine(meshFolder, "SM_SciFi_Buff.masset"), "Buff", materialFolder, 15.0f);
        Drone().Save(Path.Combine(meshFolder, "SM_SciFi_Drone.masset"), "Drone", materialFolder, 1.6f);
    }
}
'@

Add-Type -TypeDefinition $Source -Language CSharp
$Content = Join-Path (Split-Path -Parent $PSScriptRoot) 'Content'
[SciFiTowers]::Generate((Resolve-Path $Content).Path)
Get-ChildItem (Join-Path $Content 'Meshes\SciFi') -Recurse -Filter *.masset | ForEach-Object { '{0,-28} {1,8} bytes' -f $_.Name, $_.Length }

// Builds the HOME Menu banner model (meta/banner.cgfx): bannertool's one-card model, with the bones,
// picture parts and spin animation of a layout from meta/banner3d.py. Uses SPICA (gdkchan, public
// domain) with spica-align.patch, see README.md here.
//   bannergen <flat.cgfx> <layout.txt> <out.cgfx>
using SPICA.Formats.CtrGfx;
using SPICA.Formats.CtrGfx.Animation;
using SPICA.Formats.CtrGfx.AnimGroup;
using SPICA.Formats.CtrGfx.Model;
using SPICA.Formats.CtrGfx.Model.Mesh;
using SPICA.Formats.Common;
using SPICA.Math3D;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Numerics;
using System.Reflection;

static class BannerGen
{
    static T Clone<T>(T o) => (T)typeof(object).GetMethod("MemberwiseClone", BindingFlags.Instance | BindingFlags.NonPublic).Invoke(o, null);

    static void SetField(object o, string name, object value) =>
        o.GetType().GetField(name, BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public).SetValue(o, value);

    static float F(string s) => float.Parse(s, CultureInfo.InvariantCulture);

    static void Main(string[] args)
    {
        Gfx g = Gfx.Open(args[0]);
        var model = (GfxModelSkeletal)g.Models[0];
        var bones = model.Skeleton.Bones;
        GfxBone root = bones[0];
        if (g.Models.Count != 1 || bones.Count != 1 || root.Name != "banner" || model.Shapes.Count != 1)
            throw new Exception("not bannertool's banner model");
        string[][] lines = File.ReadAllLines(args[1]).Select(l => l.Split(' ')).ToArray();

        // Bones: children of the root "banner" (a billboard, as bannertool made it).
        foreach (string[] l in lines.Where(l => l[0] == "bone"))
        {
            GfxBone parent = bones[l[2]], b = Clone(root);
            b.Name = l[1];
            b.Index = bones.Count;
            b.ParentIndex = parent.Index;
            b.Parent = parent;
            b.Child = null;
            b.NextSibling = null;
            b.PrevSibling = null;
            b.Translation = new Vector3(F(l[3]), F(l[4]), F(l[5]));
            b.Rotation = new Vector3(F(l[6]), F(l[7]), F(l[8]));
            b.Scale = Vector3.One;
            b.BillboardMode = Enum.Parse<GfxBillboardMode>(l[9]);
            b.Flags = GfxBoneFlags.IsScaleUniform | GfxBoneFlags.IsNeededRendering |
                      GfxBoneFlags.IsLocalMtxCalculate | GfxBoneFlags.IsWorldMtxCalculate;
            b.Flags |= GfxBoneFlags.IsScaleVolumeOne;
            if (b.Rotation == Vector3.Zero && !lines.Any(s => s[0] == "spin" && s[1] == b.Name)) b.Flags |= GfxBoneFlags.IsRotationZero;
            if (b.Translation == Vector3.Zero) b.Flags |= GfxBoneFlags.IsTranslationZero;
            Matrix4x4 local = Matrix4x4.CreateRotationX(b.Rotation.X) * Matrix4x4.CreateRotationY(b.Rotation.Y) *
                              Matrix4x4.CreateRotationZ(b.Rotation.Z) * Matrix4x4.CreateTranslation(b.Translation);
            // (the root's stored world matrix is stale in bannertool's model: use its local one)
            Matrix4x4 world = local * (Matrix4x4)(parent == root ? root.LocalTransform : parent.WorldTransform);
            Matrix4x4.Invert(world, out Matrix4x4 inv);
            b.LocalTransform = new Matrix3x4(local);
            b.WorldTransform = new Matrix3x4(world);
            b.InvWorldTransform = new Matrix3x4(inv);
            if (parent.Child == null) parent.Child = b;
            else
            {
                GfxBone last = parent.Child;
                while (last.NextSibling != null) last = last.NextSibling;
                last.NextSibling = b;
                b.PrevSibling = last;
            }
            bones.Add(b);
        }

        // Picture parts: one submesh (and so one bone) each, in layout order (the drawing order).
        GfxShape shape = model.Shapes[0];
        var vbuf = (GfxVertexBufferInterleaved)shape.VertexBuffers[0];
        if (vbuf.VertexStride != 20) throw new Exception("unexpected vertex format");
        GfxSubMesh templateSub = shape.SubMeshes[0];
        GfxFace templateFace = templateSub.Faces[0];
        var vertices = new MemoryStream();
        var w = new BinaryWriter(vertices);
        shape.SubMeshes.Clear();
        int n = 0;
        foreach (string[] l in lines.Where(l => l[0] == "quad"))
        {
            float ax0 = F(l[2]), ay0 = F(l[3]), ax1 = F(l[4]), ay1 = F(l[5]);
            float x0 = F(l[6]), y0 = F(l[7]), x1 = F(l[8]), y1 = F(l[9]), z = F(l[10]);
            float u0 = (ax0 + 0.5f) / 256, u1 = (ax1 - 0.5f) / 256, vt = 1 - (ay0 + 0.5f) / 128, vb = 1 - (ay1 - 0.5f) / 128;
            foreach (var (x, y, u, v) in new[] { (x0, y0, u0, vb), (x1, y0, u1, vb), (x0, y1, u0, vt), (x1, y1, u1, vt) })
            {
                w.Write(x); w.Write(y); w.Write(z); w.Write(u); w.Write(v);
            }
            var sub = new GfxSubMesh { Skinning = templateSub.Skinning };
            sub.BoneIndices.Add(bones[l[1]].Index);
            GfxFace face = Clone(templateFace);
            SetField(face, "FaceDescriptors", new List<GfxFaceDescriptor>());
            GfxFaceDescriptor desc = Clone(templateFace.FaceDescriptors[0]);
            SetField(desc, "RawBuffer", new byte[] { (byte)n, (byte)(n + 1), (byte)(n + 2), (byte)(n + 1), (byte)(n + 3), (byte)(n + 2) });
            face.FaceDescriptors.Add(desc);
            sub.Faces.Add(face);
            shape.SubMeshes.Add(sub);
            n += 4;
        }
        if (n > 256) throw new Exception("too many vertices for 8-bit indices");
        vbuf.RawBuffer = vertices.ToArray();

        // Animation, one loop with all of these in it:
        //   spin <bone> <frames> <turns>          the bone turns around its Y axis `turns` times (negative: the other way)
        //   show <bone> <frames> <frame> <shown>...  1: the bone is where the layout puts it; 0: 200 units above,
        //                                             off the banner (linear between keys, so give two keys a frame apart)
        GfxAnimation anim = null;
        foreach (string[] l in lines.Where(l => l[0] == "spin" || l[0] == "show"))
        {
            GfxBone b = bones[l[1]];
            float frames = F(l[2]);
            var group = model.AnimationsGroup["SkeletalAnimation"];
            var member = Clone((GfxAnimGroupBone)group.Elements["banner"]);
            member.Name = member.ObjName = member.BoneName = b.Name;
            group.Elements.Add(member);

            var t = new GfxAnimTransform();
            void Keys(GfxFloatKeyFrameGroup k, params (float Frame, float Value)[] keys)
            {
                k.StartFrame = 0;
                k.EndFrame = frames;
                k.IsLinear = true;
                k.Quantization = KeyFrameQuantization.StepLinear64;
                k.PreRepeat = k.PostRepeat = GfxLoopType.Repeat;
                foreach (var (f, v) in keys) k.KeyFrames.Add(new KeyFrame(f, v, 0, 0));
            }
            void Constant(GfxFloatKeyFrameGroup k, float v) { k.KeyFrames.Add(new KeyFrame(0, v, 0, 0)); k.EndFrame = frames; }
            Constant(t.RotationX, b.Rotation.X); Constant(t.RotationZ, b.Rotation.Z);
            Constant(t.TranslationX, b.Translation.X); Constant(t.TranslationZ, b.Translation.Z);
            Constant(t.ScaleX, 1); Constant(t.ScaleY, 1); Constant(t.ScaleZ, 1);
            if (l[0] == "spin")
            {
                Keys(t.RotationY, (0, 0), (frames, 2 * MathF.PI * F(l[3])));
                Constant(t.TranslationY, b.Translation.Y);
            }
            else
            {
                // Not hidden by scale: a scale near 0 drew a banner-filling blob on the console.
                var keys = Enumerable.Range(0, (l.Length - 3) / 2)
                    .Select(i => (F(l[3 + 2 * i]), b.Translation.Y + (F(l[4 + 2 * i]) > 0.5f ? 0 : 200f))).ToArray();
                Keys(t.TranslationY, keys);
                Constant(t.RotationY, b.Rotation.Y);
            }

            if (anim == null)
            {
                anim = new GfxAnimation { Name = "COMMON", TargetAnimGroupName = "SkeletalAnimation", LoopMode = GfxLoopMode.Loop, FramesCount = frames };
                SetField(anim, "Header", new SPICA.Formats.CtrGfx.GfxRevHeader { MagicNumber = 0x4D4E4143 /* CANM */, Revision = 0x05000000 });
                g.SkeletalAnimations.Add(anim);
            }
            var elem = new GfxAnimationElement { Name = b.Name, PrimitiveType = GfxPrimitiveType.Transform, Content = t };
            SetField(elem, "Name2", b.Name); // the bone the track drives, as in Nintendo's banners (SPICA leaves it empty)
            anim.Elements.Add(elem);
        }

        Gfx.Save(args[2], g);
    }
}

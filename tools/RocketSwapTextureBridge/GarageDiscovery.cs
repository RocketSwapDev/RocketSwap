using System.Diagnostics;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace RocketSwap.Textures;

internal static class GarageDiscovery
{
    // System.Text.Json binds this cached profile through constructor parameter
    // names. Keep the entire contract stable in protected release helpers.
    [System.Reflection.Obfuscation(Exclude = true, ApplyToMembers = true)]
    internal sealed record BodyProfile(string Package, string Mesh, string Diffuse, string Chassis, string Mask, int[] Roles);

    internal static string Run(string exporter, string packages, params string[] args)
    {
        var start=new ProcessStartInfo(exporter){UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true};
        foreach(var arg in args)start.ArgumentList.Add(arg);
        start.ArgumentList.Add("-game=rocketleague");start.ArgumentList.Add("-path="+packages);
        using var process=Process.Start(start) ?? throw new IOException("Garage helper unavailable. [RS-G01]");
        var stdout=process.StandardOutput.ReadToEndAsync();var stderr=process.StandardError.ReadToEndAsync();
        if(!process.WaitForExit(45000)){process.Kill(true);throw new IOException("Garage discovery timed out. [RS-G01]");}
        Task.WaitAll(stdout,stderr);
        return stdout.Result;
    }

    internal static string[] Objects(string listing,string type) => Regex.Matches(listing,@"(?m)^\s*\d+\s+[A-Fa-f0-9]+\s+[A-Fa-f0-9]+\s+"+Regex.Escape(type)+@"\s+(\S+)\s*$")
        .Select(m=>m.Groups[1].Value).Distinct(StringComparer.OrdinalIgnoreCase).ToArray();

    internal static string CatalogPackage(string catalogDir,int bodyId)
    {
        using var catalog=JsonDocument.Parse(File.ReadAllText(Path.Combine(catalogDir,"bodies_catalog.json")));
        foreach(var body in catalog.RootElement.GetProperty("bodies").EnumerateArray())
            if(body.GetProperty("id").GetString()==bodyId.ToString()){
                string package=body.GetProperty("body_upk").GetString()!;
                if(Path.GetFileName(package)!=package)throw new InvalidDataException("Invalid catalog package.");
                return package;
            }
        throw new InvalidDataException("Car is missing from the installed catalog. [RS-G04]");
    }

    internal static BodyProfile Discover(string exporter,string packages,string package)
    {
        string listing=Run(exporter,packages,"-list",package);
        var meshes=Objects(listing,"SkeletalMesh");
        string stem=Path.GetFileNameWithoutExtension(package).Replace("_SF","",StringComparison.OrdinalIgnoreCase);
        string? mesh=meshes.FirstOrDefault(n=>n.Equals(stem+"_SK",StringComparison.OrdinalIgnoreCase));
        mesh ??= meshes.Length==1?meshes[0]:null;
        // Transforming / tiered bodies ship several meshes: prefer the drivable car,
        // then the base tier, then the final asset.
        mesh ??= meshes.FirstOrDefault(n=>n.EndsWith("_car_SK",StringComparison.OrdinalIgnoreCase))
              ?? meshes.FirstOrDefault(n=>n.Contains("tier1",StringComparison.OrdinalIgnoreCase))
              ?? meshes.FirstOrDefault(n=>n.Contains("final",StringComparison.OrdinalIgnoreCase))
              ?? meshes.FirstOrDefault(n=>n.EndsWith("_SK",StringComparison.OrdinalIgnoreCase)&&!n.Contains("MATID",StringComparison.OrdinalIgnoreCase));
        if(mesh==null)throw new InvalidDataException("This car needs a model mapping. [RS-G05]");
        string dump=Run(exporter,packages,"-dump","-noanim",package,mesh);
        var refs=Regex.Matches(dump,@"Materials\[(\d+)\] = Material(?:InstanceConstant|3)'([^']+)'");
        if(refs.Count==0)throw new InvalidDataException("This car's materials could not be resolved. [RS-G05]");
        var roles=new int[refs.Count];string diffuse="",chassis="",mask="";
        foreach(Match reference in refs){
            int slot=int.Parse(reference.Groups[1].Value);
            if(slot>=roles.Length)throw new InvalidDataException("Invalid material slots. [RS-G05]");
            string material=reference.Groups[2].Value.Split('.').Last();
            string materialDump=Run(exporter,packages,"-dump","-noanim",package,material);
            var parameters=Regex.Matches(materialDump,@"ParameterValue = Texture2D'[^']*\.([^'.]+)'\s+ParameterName = (\w+)")
                .GroupBy(m=>m.Groups[2].Value,StringComparer.OrdinalIgnoreCase)
                .ToDictionary(g=>g.Key,g=>g.Last().Groups[1].Value,StringComparer.OrdinalIgnoreCase);
            string texture=parameters.GetValueOrDefault("Diffuse",parameters.GetValueOrDefault("BaseColor",""));
            // Older bodies name the paint mask "Skin"; newer ones use "BodyMasks".
            string paintMask=parameters.GetValueOrDefault("Skin",parameters.GetValueOrDefault("BodyMasks",parameters.GetValueOrDefault("BodyMask","")));
            var parent=Regex.Match(materialDump,@"Parent = Material(?:InstanceConstant|3)'([^']+)'");
            string ident=(material+" "+(parent.Success?parent.Groups[1].Value:"")).ToLowerInvariant();
            bool Has(params string[] words)=>words.Any(w=>ident.Contains(w));
            if(paintMask.Length>0&&texture.Length>0){
                // The first paintable section drives the editor; extra sections with
                // their own artwork are shown as trim rather than rejecting the car.
                if(diffuse.Length==0){roles[slot]=1;diffuse=texture;mask=paintMask;}
                else roles[slot]=diffuse.Equals(texture,StringComparison.OrdinalIgnoreCase)?1:3;
            }
            else if(Has("windshield","glass","window","lens"))roles[slot]=4;
            else if(texture.Length==0&&Has("decal","sticker","overlay"))roles[slot]=5;
            else if(Has("trim","plastic","rubber","tire","tyre","grille","interior"))roles[slot]=3;
            else if(texture.Length>0&&(chassis.Length==0||chassis.Equals(texture,StringComparison.OrdinalIgnoreCase))){roles[slot]=0;chassis=texture;}
            else roles[slot]=3;
        }
        if(diffuse.Length==0||mask.Length==0)throw new InvalidDataException("This car has a fixed paint job in Rocket League, so it can't take a custom decal. [RS-G05]");
        if(chassis.Length==0)chassis=diffuse;
        return new(package,mesh,diffuse,chassis,mask,roles);
    }

    internal static (string Package,string Texture,bool Diffuse) Decal(string catalogDir,int bodyId,int decalId,string exporter,string packages,string cooked)
    {
        using var bodies=JsonDocument.Parse(File.ReadAllText(Path.Combine(catalogDir,"bodies_catalog.json")));
        string bodyName=bodies.RootElement.GetProperty("bodies").EnumerateArray().First(b=>b.GetProperty("id").GetString()==bodyId.ToString()).GetProperty("name").GetString()!;
        using var catalog=JsonDocument.Parse(File.ReadAllText(Path.Combine(catalogDir,"skins_catalog.json")));
        foreach(var car in catalog.RootElement.GetProperty("cars").EnumerateObject()){
            if(!car.Name.Equals(bodyName,StringComparison.OrdinalIgnoreCase))continue;
            foreach(var skin in car.Value.GetProperty("skins").EnumerateArray()){
                if(skin.GetProperty("id").GetString()!=decalId.ToString())continue;
                if(skin.TryGetProperty("universal",out var universal)&&universal.GetBoolean())
                    throw new InvalidDataException("This decal needs animated-material support. [RS-G06]");
                string package=skin.GetProperty("skin_upk").GetString()!;
                if(Path.GetFileName(package)!=package)throw new InvalidDataException("Invalid decal package.");
                string target=Path.Combine(packages,package),source=Path.Combine(cooked,package);
                if(!File.Exists(target)||File.GetLastWriteTimeUtc(target)<File.GetLastWriteTimeUtc(source))DecalPatcher.PrepareGaragePackage(source,target);
                return DecalTexture(exporter,packages,package,bodyName);
            }
        }
        throw new InvalidDataException("This decal is not compatible with this car. [RS-G04]");
    }

    // Reads the decal's own material to find which texture the game paints with.
    // Mask decals (Skin / _RGB) tint with the editor colors; diffuse decals
    // (esports and licensed designs) carry their final artwork.
    static (string Package,string Texture,bool Diffuse) DecalTexture(string exporter,string packages,string package,string bodyName)
    {
        string listing=Run(exporter,packages,"-list",package);
        string own=Path.GetFileNameWithoutExtension(package).Replace("_SF","",StringComparison.OrdinalIgnoreCase);
        bool Owned(string path)=>path.StartsWith(own+".",StringComparison.OrdinalIgnoreCase)||path.StartsWith(own+"_SF.",StringComparison.OrdinalIgnoreCase);
        string Leaf(string path)=>path.Split('.').Last();
        string? mask=null,diffuse=null,paintedSkin=null;
        foreach(string material in Objects(listing,"MaterialInstanceConstant")){
            if(material.Contains("chassis",StringComparison.OrdinalIgnoreCase))continue;
            string dump=Run(exporter,packages,"-dump","-noanim",package,material);
            foreach(Match m in Regex.Matches(dump,@"ParameterValue = Texture2D'([^']+)'\s+ParameterName = (\w+)")){
                string path=m.Groups[1].Value,name=m.Groups[2].Value;
                if(!Owned(path))continue;
                if(name.Contains("Diffuse_Skin",StringComparison.OrdinalIgnoreCase)&&!name.EndsWith("Mask",StringComparison.OrdinalIgnoreCase))paintedSkin??=Leaf(path);
                else if(name.Equals("Skin",StringComparison.OrdinalIgnoreCase)||name.Equals("Decal",StringComparison.OrdinalIgnoreCase)||name.Equals("DecalMask",StringComparison.OrdinalIgnoreCase))mask??=Leaf(path);
                else if(name.Equals("Diffuse",StringComparison.OrdinalIgnoreCase)||name.Equals("BaseColor",StringComparison.OrdinalIgnoreCase))diffuse??=Leaf(path);
            }
        }
        if(paintedSkin!=null)return(package,paintedSkin,true);
        if(mask!=null)return(package,mask,false);
        if(diffuse!=null)return(package,diffuse,true);
        // Materials that could not be read: fall back to the texture naming convention,
        // preferring the one made for this body when a package carries several.
        var textures=Objects(listing,"Texture2D").Where(n=>Regex.IsMatch(n,@"_(RGBA?\d*|Mask)$",RegexOptions.IgnoreCase)).ToArray();
        string token=own.Split('_').Skip(1).FirstOrDefault()??"";
        string? pick=textures.FirstOrDefault(n=>token.Length>0&&n.Contains(token,StringComparison.OrdinalIgnoreCase))??(textures.Length==1?textures[0]:null);
        if(pick!=null)return(package,pick,false);
        // Painted designs named like "Skin_Fennec_Complexity_Away_Diffuse".
        string? painted=Objects(listing,"Texture2D").FirstOrDefault(n=>
            Regex.IsMatch(n,@"^(skin|decal)_.*_(diffuse|d)$",RegexOptions.IgnoreCase));
        if(painted!=null)return(package,painted,true);
        throw new InvalidDataException("This decal uses a custom material Decal Studio can't preview yet. [RS-G06]");
    }
}

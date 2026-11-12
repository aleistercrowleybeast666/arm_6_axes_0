using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.Serialization;
using System.Runtime.Serialization.Formatters.Binary;

// Data-only validation. Every named serialized class is rebound to this inert
// holder. Does not load vendor DLLs, construct controls, or run UI/event code.
[Serializable]
public sealed class SafeHolder : ISerializable {
    public string Name;
    public readonly Dictionary<string, object> Fields = new Dictionary<string, object>();
    private SafeHolder(SerializationInfo info, StreamingContext context) {
        Name = info.FullTypeName;
        foreach (SerializationEntry entry in info) Fields.Add(entry.Name, entry.Value);
    }
    public void GetObjectData(SerializationInfo info, StreamingContext context) {
        throw new NotSupportedException();
    }
}
public sealed class DataOnlyBinder : SerializationBinder {
    public override Type BindToType(string assemblyName, string typeName) {
        if (typeName.EndsWith("[]")) return typeof(SafeHolder[]);
        return typeof(SafeHolder);
    }
}
public static class ValidateNrbfData {
    public static string Read(string path) {
        BinaryFormatter fmt = new BinaryFormatter();
        fmt.Binder = new DataOnlyBinder();
        using (FileStream stream = File.OpenRead(path)) {
            SafeHolder root = (SafeHolder)fmt.Deserialize(stream);
            return "PASS inert .NET BinaryFormatter: " + root.Fields.Count + " root fields; " + stream.Position + " bytes";
        }
    }
}

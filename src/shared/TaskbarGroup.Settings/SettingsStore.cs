namespace TaskbarGroup.Settings;

public sealed class SettingsStore
{
    private readonly string directory;
    private readonly string recoveryDirectory;
    private readonly string currentPath;
    private readonly string backupPath;
    private readonly string lockPath;

    internal SettingsStore(string userDirectory)
    {
        directory = Path.Combine(userDirectory, "settings");
        recoveryDirectory = Path.Combine(userDirectory, "recovery");
        currentPath = Path.Combine(directory, "settings.json");
        backupPath = Path.Combine(recoveryDirectory, "last-known-good.json");
        lockPath = Path.Combine(directory, "write.lock");
    }

    public static SettingsStore ForCurrentUser()
    {
        string local = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
        if (string.IsNullOrEmpty(local) || !Path.IsPathFullyQualified(local))
            throw new InvalidOperationException("The per-user application data directory is unavailable.");
        return new SettingsStore(Path.Combine(local, "TaskbarGroupExtension"));
    }

    public SettingsDocument Load()
    {
        try
        {
            return ReadDocument(currentPath);
        }
        catch (FileNotFoundException) { return SettingsDocument.Empty; }
        catch (DirectoryNotFoundException) { return SettingsDocument.Empty; }
    }

    public SettingsDocument Save(SettingsDocument updated)
    {
        using var writerLock = OpenWriterLock();
        var current = Load();
        if (!StringComparer.Ordinal.Equals(current.Revision, updated.Revision))
            throw new InvalidDataException("Settings changed in another window. Reload before saving.");
        return Install(updated, preserveCurrentAsBackup: true);
    }

    public SettingsDocument RecoverDisabled()
    {
        using var writerLock = OpenWriterLock();
        var backup = ReadDocument(backupPath);
        return Install(backup with { Enabled = false }, preserveCurrentAsBackup: false);
    }

    public SettingsDocument ResetDisabled()
    {
        using var writerLock = OpenWriterLock();
        return Install(SettingsDocument.Empty, preserveCurrentAsBackup: false);
    }

    public void ExportToPath(string destinationPath)
    {
        if (string.IsNullOrWhiteSpace(destinationPath) || !Path.IsPathFullyQualified(destinationPath))
            throw new InvalidDataException("Export destination must be a full local file path.");
        using var writerLock = OpenWriterLock();
        var current = Load();
        byte[] bytes = SettingsFormat.Write(current);
        string? parent = Path.GetDirectoryName(destinationPath);
        if (!string.IsNullOrEmpty(parent))
            Directory.CreateDirectory(parent);
        using var stream = new FileStream(destinationPath, FileMode.Create, FileAccess.Write, FileShare.None);
        stream.Write(bytes);
        stream.Flush(flushToDisk: true);
    }

    public SettingsDocument ImportDisabledFromPath(string sourcePath)
    {
        if (string.IsNullOrWhiteSpace(sourcePath) || !Path.IsPathFullyQualified(sourcePath))
            throw new InvalidDataException("Import source must be a full local file path.");
        using var writerLock = OpenWriterLock();
        var imported = ReadDocument(sourcePath);
        return Install(imported with { Enabled = false }, preserveCurrentAsBackup: true);
    }

    private FileStream OpenWriterLock()
    {
        Directory.CreateDirectory(directory);
        Directory.CreateDirectory(recoveryDirectory);
        return new FileStream(lockPath, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None);
    }

    private SettingsDocument Install(SettingsDocument document, bool preserveCurrentAsBackup)
    {
        var updated = document with { Revision = Guid.NewGuid().ToString("N") };
        byte[] bytes = SettingsFormat.Write(updated);
        string tempPath = Path.Combine(directory, $".{updated.Revision}.tmp");
        bool created = false;
        try
        {
            using (var stream = new FileStream(tempPath, FileMode.CreateNew, FileAccess.Write, FileShare.None))
            {
                created = true;
                stream.Write(bytes);
                stream.Flush(flushToDisk: true);
            }
            if (preserveCurrentAsBackup && File.Exists(currentPath))
                File.Replace(tempPath, currentPath, backupPath);
            else
                File.Move(tempPath, currentPath, overwrite: true);
            created = false;
            return updated;
        }
        finally
        {
            if (created)
                File.Delete(tempPath);
        }
    }

    private static SettingsDocument ReadDocument(string path)
    {
        using var stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete);
        if (stream.Length > SettingsFormat.MaxBytes)
            throw new InvalidDataException("The settings file is too large.");
        byte[] bytes = new byte[stream.Length];
        stream.ReadExactly(bytes);
        if (stream.ReadByte() != -1)
            throw new InvalidDataException("The settings file changed during reading.");
        return SettingsFormat.Parse(bytes);
    }
}

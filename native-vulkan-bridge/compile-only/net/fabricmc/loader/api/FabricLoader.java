package net.fabricmc.loader.api;
import java.nio.file.Path;
public abstract class FabricLoader {
  public static FabricLoader getInstance() { throw new UnsupportedOperationException("Compile-only API"); }
  public abstract Path getGameDir();
}

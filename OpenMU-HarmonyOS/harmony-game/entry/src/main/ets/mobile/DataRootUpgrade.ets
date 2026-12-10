// Transactional directory publication. A complete staging marker precedes either rename.
// The backup remains authoritative until the replacement is verified; recovery never deletes it first.
export interface DataRootFiles {
  exists(path: string): boolean;
  ready(path: string): boolean;
  rename(source: string, destination: string): void;
  remove(path: string): void;
}

export class DataRootUpgrade {
  private root: string;
  private files: DataRootFiles;

  constructor(root: string, files: DataRootFiles) {
    this.root = root;
    this.files = files;
  }

  recover(): void {
    const backup = this.root + '.backup';
    if (!this.files.exists(backup)) {
      return;
    }
    if (this.files.ready(this.root)) {
      this.cleanBackup(backup);
      return;
    }
    if (this.files.exists(this.root)) {
      const staging = this.root + '.staging';
      if (this.files.exists(staging)) {
        this.files.remove(staging);
      }
      this.files.rename(this.root, staging);
    }
    this.files.rename(backup, this.root);
  }

  publish(): void {
    const staging = this.root + '.staging';
    const backup = this.root + '.backup';
    this.recover();
    if (!this.files.ready(staging)) {
      throw new Error('暂存数据不完整，保留当前数据');
    }
    if (this.files.exists(this.root)) {
      this.files.rename(this.root, backup);
    }
    try {
      this.files.rename(staging, this.root);
      if (!this.files.ready(this.root)) {
        throw new Error('新数据校验失败');
      }
    } catch (error) {
      if (this.files.exists(backup)) {
        if (this.files.exists(this.root)) {
          this.files.rename(this.root, staging);
        }
        this.files.rename(backup, this.root);
      }
      throw error;
    }
    // A cleanup failure leaves two complete copies, never no last-known-good copy.
    if (this.files.exists(backup)) {
      this.cleanBackup(backup);
    }
  }

  private cleanBackup(backup: string): void {
    try {
      this.files.remove(backup);
    } catch (error) {
      // Publication already succeeded. Keep the redundant backup and retry cleanup on next launch.
    }
  }
}
